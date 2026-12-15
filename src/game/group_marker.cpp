// SPDX-License-Identifier: CC0-1.0
// The deferred requests (QueueDeferredRequest queues one in g_deferredRequests,
// BucketDeferredRequests sorts them by group), the VIF set-up each group's marker runs
// (PrepareBasicGroup ... PrepareUnzoomedGroup, called with the marker, which they do not use), a
// GS sprite writer (WriteColoredSpritePacket) and the init function of the game's table
// g_startupInitializers that fills the 18 group markers (InitGroupMarkers). Its data is the two
// projection vectors below, then three uninitialized globals in the order group_marker.h declares
// them: g_deferredQueue, g_projectionExtraConstants and the group markers g_groupMarkers, after
// which it is named.
#include "common.h"
#include "screen_element.h"
#include "sort_compare_fn.h"
#include "functions/collider.h"
#include "world.h"
#include "list_iter.h"
#include "globals.h"
#include "camera.h"
#include "packet_writer.h"
#include "ee_registers.h"
#include "gs_registers.h"
#include "screen_to_gs.h"
#include "group_marker.h"
#include "deferred_request.h"
#include "screen_flash.h"
#include "render_frame.h"
#include "warp_page.h"
#include "functions/effect_spawner.h"
#include "functions/main_loop.h"
#include "functions/packet_writer.h"
#include "functions/render_frame.h"
#include "functions/vif_writer.h"
#include "functions/camera.h"
#include "functions/game_progress.h"

// The deferred requests (deferred_request.h).
DeferredRequest g_deferredRequests[0x20000 / sizeof(DeferredRequest)] __attribute__((aligned(128)));

s32 g_projectionConstantsUploaded;
s32 g_colorCleared __attribute__((aligned(16)));
s32 g_depthCleared;
u32 g_cameraUploadedThisFrame;
extern u8 g_frameClearPacket[];
extern u8 g_depthClearPacket[];
extern u8 g_groupMicroprogram[];
extern u8 g_groupMicroprogramEnd[];
extern u8 g_alternateMicroprogram[];
extern u8 g_alternateMicroprogramEnd[];
extern void* g_maskImageUploads[];
extern s32 g_vu1BufferBase;

void UploadProjectionConstants(void);
void UploadCameraOncePerFrame(void);
void ClearFrameOnce(void);

// The scale and offset the projection constants upload (UploadProjectionConstants); DrawProjectedLine reads
// them too.
f32 g_projectionScale[4] = { 33218888.0f, 33218888.0f, 4.2520177e+09f, 0.0f };
f32 g_projectionOffset[4] = { 8.623489e+09f, 8.623489e+09f, 1.2884902e+10f, 0.0f };

// The deferred request queue, a GIF tag and the group markers: no initializer.
DeferredQueue g_deferredQueue;
s32 g_projectionExtraConstants[4];
DeferredRequest g_groupMarkers[18];

// The deferred request table holds this many entries; requests beyond it are dropped.
#define DEFERRED_REQUEST_CAPACITY 0x400
// The number of draw groups (and group markers).
#define GROUP_MARKER_COUNT 18

// Queues a copy of a draw request for SubmitDeferredRequests, when the table has room.
// g_deferredQueue points at the next free 128-byte entry of g_deferredRequests; the copy is
// written through the uncached segment.
void QueueDeferredRequest(DeferredRequest* request)
{
    DeferredRequest* slot = g_deferredQueue.next;
    if ((u32)(slot - g_deferredRequests) < DEFERRED_REQUEST_CAPACITY) {
        g_deferredQueue.next = slot + 1;
        *(DeferredRequest*)((u32)slot | EE_UNCACHED) = *request;
    }
}

// Sort comparison for pointers to deferred requests: larger depth first, ties broken by address
// (in entries of 128 bytes).
int CompareEntriesByValueDescending(DeferredRequest** a, DeferredRequest** b)
{
    DeferredRequest* left = *a;
    DeferredRequest* right = *b;
    if (right->depth < left->depth) return -1;
    if (left->depth < right->depth) return 1;
    return ((s32)left - (s32)right) >> 7;
}

// Heap sorts the requests of one group of BucketDeferredRequests' list, deepest first.
static inline void SortGroupByDepth(void** out, s32* groupFirst, s32* groupEnd, s32 group)
{
    s32 groupCount = groupEnd[group] - groupFirst[group];
    HeapSortRecords(&out[groupFirst[group]], groupCount, sizeof(void*), (SortCompareFn)CompareEntriesByValueDescending);
}

// Sorts the frame's deferred draw requests by their group (0 to 17) into out: each non-empty
// group begins with that group's marker (when it has a callback) followed by its requests in
// order, and groups 4, 8, DRAW_GROUP_TRANSLUCENT and DRAW_GROUP_BACKGROUND are then heap sorted by
// depth, farthest first. Gives the total count.
s32 BucketDeferredRequests(s32 count, DeferredRequest* requests, void** out)
{
    s32 nextSlot[GROUP_MARKER_COUNT];
    s32 groupFirst[GROUP_MARKER_COUNT];
    s32 groupEnd[GROUP_MARKER_COUNT];
    s32 j;
    s32 i;
    // Count the requests of each group
    for (i = 0; i < GROUP_MARKER_COUNT; i++) groupEnd[i] = 0;
    for (j = 0; j < count; j++) groupEnd[requests[j].group]++;
    // Turn the counts into each group's first request slot in out, after its marker; groupEnd[i]
    // becomes the end of group i
    groupFirst[0] = 0;
    if (groupEnd[0] > 0 && g_groupMarkers[0].callback != NULL) {
        out[0] = &g_groupMarkers[0];
        groupFirst[0] = 1;
        groupEnd[0]++;
    }
    nextSlot[0] = groupFirst[0];
    for (i = 1; i < GROUP_MARKER_COUNT; i++) {
        groupFirst[i] = groupEnd[i - 1];
        if (groupEnd[i] > 0 && g_groupMarkers[i].callback != NULL) {
            out[groupFirst[i]] = &g_groupMarkers[i];
            groupFirst[i]++;
        }
        groupEnd[i] += groupFirst[i];
        nextSlot[i] = groupFirst[i];
    }
    // Scatter the requests into their groups, in order
    for (j = 0; j < count; j++, requests++) {
        s32 group = requests->group;
        out[nextSlot[group]++] = requests;
    }
    // Sort four of the groups by depth, deepest first
    SortGroupByDepth(out, groupFirst, groupEnd, 4);
    SortGroupByDepth(out, groupFirst, groupEnd, 8);
    SortGroupByDepth(out, groupFirst, groupEnd, DRAW_GROUP_TRANSLUCENT);
    SortGroupByDepth(out, groupFirst, groupEnd, DRAW_GROUP_BACKGROUND);
    return groupEnd[GROUP_MARKER_COUNT - 1];
}

// The slot of an object's function table that queues its draw requests.
#define DRAW_HOOK_SLOT 40

// Per-frame walk of the world's three lists: calls the draw hook of each object in the first two
// (resetting the deferred request cursor first) and updates each screen flash of the third.
void RunWorldFrameLists(World* self, Camera* camera)
{
    ListFrame startFrame;
    ListFrame stepFrame;
    ListFrame fadeFrame;
    // The draw hook of each object waiting to start (the deferred requests start empty)
    s32 startList = (s32)&self->activeRoots;
    startFrame.link = (u8*)startList;
    startFrame.list = (ObjectList*)startList;
    s32 outerFrame = (s32)g_activeListFrames;
    s32 startOffset = ((ObjectList*)startList)->offset;
    g_deferredQueue.next = g_deferredRequests;
    g_activeListFrames = &startFrame;
    startFrame.prev = (ListFrame*)outerFrame;
    startFrame.offset = startOffset;
    s32 startHead = *(s32*)startList;
    startFrame.link = (u8*)(startHead + startOffset);
    s32 node = startHead;
    while (node != 0) {
        ScreenFlash* object = (ScreenFlash*)node;
        object->methods[DRAW_HOOK_SLOT](object, camera, 0);
        s32 next = *(s32*)startFrame.link;
        startFrame.link = (u8*)(next + startFrame.offset);
        node = next;
    }
    // The draw hook of each stepped root object
    s32 stepList = (s32)&self->steppedRootObjects;
    s32 stepOuterFrame = (s32)g_activeListFrames;
    stepFrame.link = (u8*)stepList;
    stepFrame.list = (ObjectList*)stepList;
    s32 stepOffset = ((ObjectList*)stepList)->offset;
    g_activeListFrames = &stepFrame;
    stepFrame.prev = (ListFrame*)stepOuterFrame;
    s32 stepHead = *(s32*)&self->steppedRootObjects;
    stepFrame.offset = stepOffset;
    stepFrame.link = (u8*)(stepHead + stepOffset);
    node = stepHead;
    while (node != 0) {
        ScreenFlash* object = (ScreenFlash*)node;
        object->methods[DRAW_HOOK_SLOT](object, camera, 0);
        s32 next = *(s32*)stepFrame.link;
        stepFrame.link = (u8*)(next + stepFrame.offset);
        node = next;
    }
    // The running screen flashes
    s32 fadeList = (s32)&self->runningScreenFlashes;
    s32 fadeOuterFrame = (s32)g_activeListFrames;
    s32 fadeOffset = ((ObjectList*)fadeList)->offset;
    fadeFrame.prev = (ListFrame*)fadeOuterFrame;
    g_activeListFrames = &fadeFrame;
    fadeFrame.list = (ObjectList*)fadeList;
    s32 fadeHead = *(s32*)&self->runningScreenFlashes;
    fadeFrame.offset = fadeOffset;
    fadeFrame.link = (u8*)(fadeHead + fadeOffset);
    node = fadeHead;
    while (node != 0) {
        UpdateScreenFlash((ScreenFlash*)node);
        s32 next = *(s32*)fadeFrame.link;
        fadeFrame.link = (u8*)(next + fadeFrame.offset);
        node = next;
    }
    g_activeListFrames = startFrame.prev;
}

// Once per run of the flag, sends the projection constants (scale, offset, extra constants and a
// world field) to the VU in one DMA packet; later calls do nothing.
void UploadProjectionConstants(void)
{
    if (g_projectionConstantsUploaded == 0) {
        g_projectionConstantsUploaded = 1;
        PacketWriter* writer = &g_vifPacketWriter;
        BeginDmaTag(writer);
        WriteVifBaseOffset(writer, 0, 0);
        CopyWordsToWriter(writer, 8, 1, (u32*)g_projectionScale, 0);
        CopyWordsToWriter(writer, 8, 1, (u32*)g_projectionOffset, 1);
        CopyWordsToWriter(writer, 0xC, 1, (u32*)g_projectionExtraConstants, 0xC);
        CopyWordsToWriter(writer, 4, 1, (u32*)&g_currentWorld->lightingParamB, 3);
        CloseDmaTag(writer);
    }
}

// Writes the camera matrices packet the first time it is called in a frame (the flag is cleared
// elsewhere).
void UploadCameraOncePerFrame(void)
{
    if (!g_cameraUploadedThisFrame) {
        g_cameraUploadedThisFrame = 1;
        WriteCameraMatricesPacket(g_camera);
    }
}

// The clear packets' size in quadwords (WriteVifDirect's count).
#define SCREEN_CLEAR_PACKET_QWORDS 0x2C

// The clear the handlers of rows 2 to 16 run before their group (PreparePortraitGroup,
// PrepareStandardGroup, PrepareAlternateBlockGroup; a frame that draws only groups 0, 1 or 17 is
// not cleared): the first time, color and depth (g_frameClearPacket, in the world's fill color);
// when the background group drew first (it sets g_colorCleared), after a flush, depth only
// (g_depthClearPacket); later calls do nothing. Both are GIF packets sent through VIF DIRECT.
void ClearFrameOnce(void)
{
    if (g_colorCleared == 0) {
        PacketWriter* writer = &g_vifPacketWriter;
        BeginDmaTag(writer);
        WriteVifDirect(writer, SCREEN_CLEAR_PACKET_QWORDS, g_frameClearPacket, 0);
        CloseDmaTag(writer);
        g_colorCleared = 1;
        g_depthCleared = 1;
    } else if (g_depthCleared == 0) {
        PacketWriter* writer = &g_vifPacketWriter;
        BeginDmaTag(writer);
        WriteVifFlush(writer);
        WriteVifDirect(writer, SCREEN_CLEAR_PACKET_QWORDS, g_depthClearPacket, 0);
        CloseDmaTag(writer);
        g_depthCleared = 1;
    }
}

// Adds the group microprogram to the packet chain, with nothing else uploaded.
void PrepareBasicGroup(DeferredRequest* marker)
{
    AddDmaRefTagIfChanged(&g_vifPacketWriter, g_groupMicroprogram, g_groupMicroprogramEnd);
}

// Prepares the background group (row 1), drawn before the clear: uploads the projection constants
// and the camera and adds the group microprogram; what the group draws takes the color clear's
// place (g_colorCleared, so ClearFrameOnce clears only depth after it); the frame's masked images
// (g_maskedImagesPacket, uploaded from GS block 0x1400, over the z buffer's pages, which the depth
// clear after this group writes over) start on PATH3 when the frame is drawn, and a FLUSHA waits
// for them before the group draws.
void PrepareBackgroundGroup(DeferredRequest* marker)
{
    UploadProjectionConstants();
    UploadCameraOncePerFrame();
    PacketWriter* writer = &g_vifPacketWriter;
    AddDmaRefTagIfChanged(writer, g_groupMicroprogram, g_groupMicroprogramEnd);
    g_colorCleared = 1;
    g_buildFrame->hasMaskedImages = 1;
    BeginDmaTag(writer);
    WriteVifFlushA(writer);
    CloseDmaTag(writer);
}

// Prepares the portrait group (row 2: a portrait arc and the parts it shows): uploads the projection
// constants, clears the frame (ClearFrameOnce) and adds the group microprogram without the camera,
// and clears the camera-uploaded flag so the next group sends the camera again.
void PreparePortraitGroup(DeferredRequest* marker)
{
    UploadProjectionConstants();
    ClearFrameOnce();
    AddDmaRefTagIfChanged(&g_vifPacketWriter, g_groupMicroprogram, g_groupMicroprogramEnd);
    g_cameraUploadedThisFrame = 0;
}

// Uploads the projection constants, the camera (once per frame) and the group constants, then
// adds the group microprogram.
void PrepareStandardGroup(DeferredRequest* marker)
{
    UploadProjectionConstants();
    UploadCameraOncePerFrame();
    ClearFrameOnce();
    AddDmaRefTagIfChanged(&g_vifPacketWriter, g_groupMicroprogram, g_groupMicroprogramEnd);
}

// The same preparation as PrepareStandardGroup but with the other microprogram block (g_alternateMicroprogram
// to g_alternateMicroprogramEnd).
void PrepareAlternateBlockGroup(DeferredRequest* marker)
{
    UploadProjectionConstants();
    UploadCameraOncePerFrame();
    ClearFrameOnce();
    AddDmaRefTagIfChanged(&g_vifPacketWriter, g_alternateMicroprogram, g_alternateMicroprogramEnd);
}

// The zoom the last group's camera matrices are written at: 1.0 in US, 0.975 in PAL.
#ifdef VERSION_EU
#define UNZOOMED_GROUP_ZOOM 0.975f
#else
#define UNZOOMED_GROUP_ZOOM 1.0f
#endif

// Prepares the last draw group: sends the group's microprogram and projection constants, the mask
// image upload when there is one, and the camera matrices with the zoom temporarily set to
// UNZOOMED_GROUP_ZOOM (restored afterwards).
void PrepareUnzoomedGroup(DeferredRequest* marker)
{
    PacketWriter* writer = &g_vifPacketWriter;
    AddDmaRefTagIfChanged(writer, g_groupMicroprogram, g_groupMicroprogramEnd);
    UploadProjectionConstants();
    UploadCameraOncePerFrame();

    // On a warp page, call the page's mask image upload chain (a DMA CALL tag), when it has one.
    if (g_mapScreenList.current != NULL) {
        void* maskUpload = g_maskImageUploads[g_mapScreenList.current->slot];
        if (maskUpload != NULL) {
            *(u64*)writer->cur = ((u64)(u32)maskUpload << 32) | DMA_TAG_CALL;
            writer->cur += 0x10;
        }
    }

    // Send the camera matrices at the fixed zoom, then put the zoom and its goal back.
    {
        f32 savedZoom = g_camera->fieldOfView;
        f32 savedZoomGoal = g_camera->fieldOfViewGoal;
        SnapCameraFieldOfView(g_camera, UNZOOMED_GROUP_ZOOM);
        WriteCameraMatricesPacket(g_camera);
        SnapCameraFieldOfView(g_camera, savedZoom);
        g_camera->fieldOfViewGoal = savedZoomGoal;
    }
}

// Draws the frame's queued requests: uploads the light volumes, clears the per-frame upload and
// clear flags, starts at the second VU1 buffer, sorts the requests into their groups
// (BucketDeferredRequests) and runs each entry's callback (a group marker's prepare function or a
// request's draw); with nothing queued it sends the frame clear packet. The queue is left closed
// (null) until RunWorldFrameLists reopens it. The camera parameter is unused.
void SubmitDeferredRequests(World* world, Camera* camera)
{
    DeferredRequest* list[DEFERRED_REQUEST_CAPACITY + GROUP_MARKER_COUNT];
    UploadLightVolumes(world);
    s32 queuedCount = g_deferredQueue.next - g_deferredRequests;
    g_colorCleared = 0;
    g_depthCleared = 0;
    g_cameraUploadedThisFrame = 0;
    g_projectionConstantsUploaded = 0;
    g_vu1BufferBase = 0x214;
    s32 count = BucketDeferredRequests(queuedCount, g_deferredRequests, (void**)list);
    g_vifPacketWriter.registerCount = 1;
    CloseDmaTag(&g_vifPacketWriter);
    for (s32 i = 0; i < count; i++) {
        list[i]->callback(list[i]);
    }
    BeginDmaTag(&g_vifPacketWriter);
    if (count == 0) {
        WriteVifDirect(&g_vifPacketWriter, SCREEN_CLEAR_PACKET_QWORDS, g_frameClearPacket, 0);
    }
    g_deferredQueue.next = NULL;
}

// Writes a flat-colored rectangle sprite from (x0, y0) to (x1, y1) in screen coordinates and an
// RGBA color to the GS packet, alpha-blended unless the alpha is 255.
void WriteColoredSpritePacket(s32 red, s32 green, s32 blue, s32 alpha, f32 x0, f32 y0, f32 x1, f32 y1, PacketWriter* writer)
{
    u32 color;
    BeginGifTag(writer, alpha < 0xFF ? GS_PRIM_SPRITE | GS_PRIM_BLEND : GS_PRIM_SPRITE, 5,
                GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
    // The GS's alpha runs 0 to 0x80: (alpha + 1) / 2 in the top byte.
    color = (((alpha + 1) & 0x1FE) << 23) | (blue << 16) | (green << 8) | red;
    // Drawn whatever the depth (the alpha test always fails but still writes the frame), and
    // blended source over destination.
    AddGifRegisterWrite(writer, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    AddGifRegisterWrite(writer, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRgbaEntry(writer, color);
    AddGifXyzfEntry(writer, ScreenToGs::X(x0), ScreenToGs::Y(y0), 0, 0);
    AddGifXyzfEntry(writer, ScreenToGs::X(x1), ScreenToGs::Y(y1), 0, 0);
}

// Sets up the draw groups: reserves a packet for the projection constants, gives each of the 18
// group markers the function that prepares that group as its callback (basic, background,
// portrait, standard, alternate block or unzoomed), and sets each marker's group to -1, no draw
// group [inference: nothing reads a marker's group; BucketDeferredRequests reads only the
// requests']. Runs once at start-up (g_startupInitializers).
void InitGroupMarkers(void)
{
    PacketWriter writer;
    s32 i;

    // The GIF tag of the projection constants: textured, fogged, blended gouraud fans of
    // coordinates, color and position.
    InitGifPacket(&writer);
    UsePacketBufferMemory(&writer, 1, g_projectionExtraConstants);
    ReserveGifPackedData(&writer, GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_TEXTURED | GS_PRIM_FOG | GS_PRIM_BLEND, 0, 3,
                         GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2), NULL);

    g_groupMarkers[0].callback = PrepareBasicGroup;
    g_groupMarkers[1].callback = PrepareBackgroundGroup;
    g_groupMarkers[2].callback = PreparePortraitGroup;
    g_groupMarkers[3].callback = PrepareStandardGroup;
    g_groupMarkers[4].callback = PrepareStandardGroup;
    g_groupMarkers[5].callback = PrepareAlternateBlockGroup;
    g_groupMarkers[6].callback = PrepareStandardGroup;
    g_groupMarkers[7].callback = PrepareStandardGroup;
    g_groupMarkers[8].callback = PrepareStandardGroup;
    g_groupMarkers[9].callback = PrepareAlternateBlockGroup;
    g_groupMarkers[12].callback = PrepareStandardGroup;
    g_groupMarkers[11].callback = PrepareStandardGroup;
    g_groupMarkers[10].callback = PrepareStandardGroup;
    g_groupMarkers[13].callback = PrepareStandardGroup;
    g_groupMarkers[14].callback = PrepareAlternateBlockGroup;
    g_groupMarkers[15].callback = PrepareAlternateBlockGroup;
    g_groupMarkers[16].callback = PrepareStandardGroup;
    g_groupMarkers[17].callback = PrepareUnzoomedGroup;

    for (i = GROUP_MARKER_COUNT - 1; i >= 0; i--) {
        g_groupMarkers[i].group = -1;
    }
}
