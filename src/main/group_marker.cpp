// SPDX-License-Identifier: CC0-1.0
// The source file from 0x19D410 to 0x19E040, built whole (config/us/files.tsv): the deferred
// requests (QueueDeferredRequest queues one in g_deferredRequests, BucketDeferredRequests sorts them by group), the VIF
// set-up each group's marker runs (PrepareBasicGroup ... PrepareUnzoomedGroup), a GS sprite writer
// (WriteColoredSpritePacket) and the init function of the game's table g_startupInitializers that fills the 18 group
// markers (InitGroupMarkers). No .rodata. Its .data (0x26ABF0 to 0x26B530) is the two projection
// vectors below, then three uninitialised globals, which GCC writes at the end of the file's
// .data in the order they are first declared (group_marker.h): g_nextDeferredRequest, g_projectionExtraConstants and the
// group markers g_groupMarkers, after which it is named.
#include "common.h"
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
#include "color_fade.h"
#include "render_frame.h"
#include "warp_page.h"
#include "asm_func.h"
#include "functions/effect_spawner.h"
#include "functions/main_loop.h"
#include "functions/pooled_object.h"
#include "functions/render_frame.h"
#include "functions/warp_menu.h"
#include "functions/camera.h"
#include "functions/game_progress.h"

typedef void (*DrawHook)(ColorFade* self, void* camera, s32 transform);
typedef s32 (*SortCompareFn)(void* a, void* b);

extern u8 g_projectionConstantsUploaded[];
extern s32 g_groupConstantsUploaded;
extern s32 g_groupConstantsCurrent;
extern u32 g_cameraUploadedThisFrame;
extern u8 g_screenClearPacketA[];
extern u8 g_screenClearPacketB[];
extern u8 g_groupMicroprogram[];
extern u8 g_groupMicroprogramEnd[];
extern u8 g_alternateMicroprogram[];
extern u8 g_alternateMicroprogramEnd[];
extern void* g_maskImageUploads[];
extern s32 g_vu1BufferBase;

void PrepareBasicGroup(void);
void PrepareFlushedGroup(void);
void PrepareGroupWithoutCamera(void);
void PrepareStandardGroup(void);
void PrepareAlternateBlockGroup(void);
void PrepareUnzoomedGroup(void);
void UploadProjectionConstants(void);
void UploadCameraOncePerFrame(void);
void UploadGroupConstants(void);
void HeapSortRecords(void* records, s32 n, s32 size, SortCompareFn cmp);

// The scale and offset the projection constants upload (UploadProjectionConstants); DrawProjectedLine reads
// them too.
f32 g_projectionScale[4] = { 33218888.0f, 33218888.0f, 4.2520177e+09f, 0.0f };
f32 g_projectionOffset[4] = { 8.623489e+09f, 8.623489e+09f, 1.2884902e+10f, 0.0f };

// The next free entry of g_deferredRequests, a GIF tag and the group markers: no initialiser.
u8 g_nextDeferredRequest[16];
s32 g_projectionExtraConstants[4];
GroupMarker g_groupMarkers[18];

// The deferred request table holds this many entries; requests beyond it are dropped.
#define DEFERRED_REQUEST_CAPACITY 0x400
// The number of draw groups (and group markers).
#define GROUP_MARKER_COUNT 18

// Queues a copy of a draw request for SubmitDeferredRequests, when the table has room.
// g_nextDeferredRequest points at the next free 128-byte entry of g_deferredRequests; the copy is
// written through the uncached segment.
void QueueDeferredRequest(DeferredRequest* request)
{
    DeferredRequest* slot = *(DeferredRequest**)g_nextDeferredRequest;
    if ((u32)(slot - g_deferredRequests) < DEFERRED_REQUEST_CAPACITY) {
        *(DeferredRequest**)g_nextDeferredRequest = slot + 1;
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
// group begins with that group's marker (when it has a handler) followed by its requests in
// order, and groups 4, 8, 13 and 1 are then heap sorted by value, descending. Gives the total
// count.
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
    if (groupEnd[0] > 0 && g_groupMarkers[0].handlerWord != 0) {
        out[0] = &g_groupMarkers[0];
        groupFirst[0] = 1;
        groupEnd[0]++;
    }
    nextSlot[0] = groupFirst[0];
    for (i = 1; i < GROUP_MARKER_COUNT; i++) {
        groupFirst[i] = groupEnd[i - 1];
        if (groupEnd[i] > 0 && g_groupMarkers[i].handlerWord != 0) {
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
    SortGroupByDepth(out, groupFirst, groupEnd, 13);
    SortGroupByDepth(out, groupFirst, groupEnd, 1);
    return groupEnd[GROUP_MARKER_COUNT - 1];
}

// The slot of an object's function table that queues its draw requests.
#define DRAW_HOOK_SLOT 40

// Per-frame walk of the world's three lists: calls the draw hook of each object in the first two
// (resetting the deferred request cursor first) and updates each colour fade of the third.
// Each walk pushes its frame on g_activeListFrames by hand: a shared push/step helper and typed
// pointer locals were tried and reorder the three set-ups, which retail schedules differently.

void RunWorldFrameLists(World* self, void* camera)
{
    ListFrame startFrame;
    ListFrame stepFrame;
    ListFrame fadeFrame;
    // The draw hook of each object waiting to start (the deferred requests start empty)
    s32 startList = (s32)&self->pendingStarts;
    startFrame.link = (u8*)startList;
    startFrame.list = (void*)startList;
    s32 outerFrame = (s32)g_activeListFrames;
    s32 startOffset = ((ObjectList*)startList)->offset;
    *(s32*)g_nextDeferredRequest = (s32)g_deferredRequests;
    g_activeListFrames = &startFrame;
    startFrame.prev = (ListFrame*)outerFrame;
    startFrame.offset = startOffset;
    s32 startHead = *(s32*)startList;
    startFrame.link = (u8*)(startHead + startOffset);
    s32 node = startHead;
    while (node != 0) {
        ColorFade* object = (ColorFade*)node;
        ((DrawHook*)object->obj)[DRAW_HOOK_SLOT](object, camera, 0);
        s32 next = *(s32*)startFrame.link;
        startFrame.link = (u8*)(next + startFrame.offset);
        node = next;
    }
    // The draw hook of each stepped root object
    s32 stepList = (s32)&self->steppedRootObjects;
    s32 outerFrame2 = (s32)g_activeListFrames;
    stepFrame.link = (u8*)stepList;
    stepFrame.list = (void*)stepList;
    s32 stepOffset = ((ObjectList*)stepList)->offset;
    g_activeListFrames = &stepFrame;
    stepFrame.prev = (ListFrame*)outerFrame2;
    s32 stepHead = *(s32*)&self->steppedRootObjects;
    stepFrame.offset = stepOffset;
    stepFrame.link = (u8*)(stepHead + stepOffset);
    node = stepHead;
    while (node != 0) {
        ColorFade* object = (ColorFade*)node;
        ((DrawHook*)object->obj)[DRAW_HOOK_SLOT](object, camera, 0);
        s32 next = *(s32*)stepFrame.link;
        stepFrame.link = (u8*)(next + stepFrame.offset);
        node = next;
    }
    // The running colour fades
    s32 fadeList = (s32)&self->runningColorFades;
    s32 outerFrame3 = (s32)g_activeListFrames;
    s32 fadeOffset = ((ObjectList*)fadeList)->offset;
    fadeFrame.prev = (ListFrame*)outerFrame3;
    g_activeListFrames = &fadeFrame;
    fadeFrame.list = (void*)fadeList;
    s32 fadeHead = *(s32*)&self->runningColorFades;
    fadeFrame.offset = fadeOffset;
    fadeFrame.link = (u8*)(fadeHead + fadeOffset);
    node = fadeHead;
    while (node != 0) {
        UpdateColorFade((ColorFade*)node);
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
    if (*(s32*)g_projectionConstantsUploaded == 0) {
        *(s32*)g_projectionConstantsUploaded = 1;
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

// The screen clear packets' size in quadwords (WriteVifDirect's count).
#define SCREEN_CLEAR_PACKET_QWORDS 0x2C

// Sends the 0x2C-quadword screen clear packet to the GIF the first time, and again (after a flush)
// when the current flag was cleared since; otherwise does nothing.
void UploadGroupConstants(void)
{
    if (g_groupConstantsUploaded == 0) {
        PacketWriter* writer = &g_vifPacketWriter;
        BeginDmaTag(writer);
        WriteVifDirect(writer, SCREEN_CLEAR_PACKET_QWORDS, g_screenClearPacketA, 0);
        CloseDmaTag(writer);
        g_groupConstantsUploaded = 1;
        g_groupConstantsCurrent = 1;
    } else if (g_groupConstantsCurrent == 0) {
        PacketWriter* writer = &g_vifPacketWriter;
        BeginDmaTag(writer);
        WriteVifFlush(writer);
        WriteVifDirect(writer, SCREEN_CLEAR_PACKET_QWORDS, g_screenClearPacketB, 0);
        CloseDmaTag(writer);
        g_groupConstantsCurrent = 1;
    }
}

// Adds the group microprogram to the packet chain, with nothing else uploaded.
void PrepareBasicGroup(void)
{
    AddDmaRefTagIfChanged(&g_vifPacketWriter, g_groupMicroprogram, g_groupMicroprogramEnd);
}

// Prepares a group that is drawn after a flush: uploads the projection constants and the camera,
// adds the group microprogram, marks the frame as holding masked images and writes a flush
// packet.
void PrepareFlushedGroup(void)
{
    UploadProjectionConstants();
    UploadCameraOncePerFrame();
    PacketWriter* writer = &g_vifPacketWriter;
    AddDmaRefTagIfChanged(writer, g_groupMicroprogram, g_groupMicroprogramEnd);
    g_groupConstantsUploaded = 1;
    g_buildFrame->hasMaskedImages = 1;
    BeginDmaTag(writer);
    WriteVifFlushA(writer);
    CloseDmaTag(writer);
}

// Uploads the projection and group constants and adds the group microprogram, and clears the
// camera-uploaded flag so the next group sends the camera again.
void PrepareGroupWithoutCamera(void)
{
    UploadProjectionConstants();
    UploadGroupConstants();
    AddDmaRefTagIfChanged(&g_vifPacketWriter, g_groupMicroprogram, g_groupMicroprogramEnd);
    g_cameraUploadedThisFrame = 0;
}

// Uploads the projection constants, the camera (once per frame) and the group constants, then
// adds the group microprogram.
void PrepareStandardGroup(void)
{
    UploadProjectionConstants();
    UploadCameraOncePerFrame();
    UploadGroupConstants();
    AddDmaRefTagIfChanged(&g_vifPacketWriter, g_groupMicroprogram, g_groupMicroprogramEnd);
}

// The same preparation as PrepareStandardGroup but with the other microprogram block (g_alternateMicroprogram
// to g_alternateMicroprogramEnd).
void PrepareAlternateBlockGroup(void)
{
    UploadProjectionConstants();
    UploadCameraOncePerFrame();
    UploadGroupConstants();
    AddDmaRefTagIfChanged(&g_vifPacketWriter, g_alternateMicroprogram, g_alternateMicroprogramEnd);
}

// The zoom the last group's camera matrices are written at.
#define UNZOOMED_GROUP_ZOOM 1.0f

// Prepares the last draw group: sends the group's microprogram and projection constants, the mask
// image upload when there is one, and the camera matrices with the zoom temporarily set to 1.0
// (restored afterwards).
void PrepareUnzoomedGroup(void)
{
    PacketWriter* writer = &g_vifPacketWriter;
    AddDmaRefTagIfChanged(writer, g_groupMicroprogram, g_groupMicroprogramEnd);
    UploadProjectionConstants();
    UploadCameraOncePerFrame();

    // On a warp page, call the page's mask image upload chain (a DMA CALL tag), when it has one.
    if (g_currentWarpPage != 0) {
        void* maskUpload = g_maskImageUploads[g_currentWarpPage->slot];
        if (maskUpload != 0) {
            *(u64*)writer->cur = ((u64)(u32)maskUpload << 32) | DMA_TAG_CALL;
            writer->cur = writer->cur + 0x10;
        }
    }

    // Send the camera matrices at the fixed zoom, then put the zoom and its goal back.
    {
        Camera* camera = g_camera;
        f32 savedZoom = camera->zoom;
        f32 savedZoomGoal = camera->zoomGoal;
        SnapCameraZoom(camera, UNZOOMED_GROUP_ZOOM);
        WriteCameraMatricesPacket(g_camera);
        SnapCameraZoom(g_camera, savedZoom);
        g_camera->zoomGoal = savedZoomGoal;
    }
}

// Draws the frame's queued requests: uploads the light volumes, clears the per-frame upload flags,
// sorts the requests into their groups (BucketDeferredRequests) and runs each entry's callback (a
// group marker's prepare function or a request's draw); with nothing queued it sends the screen
// clear packet. The queue is left closed (null) until RunWorldFrameLists reopens it. The caller
// passes the camera too, unused here; the four flags are cleared in address order.
void SubmitDeferredRequests(World* world, void* camera)
{
    DeferredRequest* list[DEFERRED_REQUEST_CAPACITY + GROUP_MARKER_COUNT];
    UploadLightVolumes(world);
    s32 queuedCount = *(DeferredRequest**)g_nextDeferredRequest - g_deferredRequests;
    g_groupConstantsUploaded = 0;
    g_groupConstantsCurrent = 0;
    g_cameraUploadedThisFrame = 0;
    *(u32*)g_projectionConstantsUploaded = 0;
    g_vu1BufferBase = 0x214;
    s32 count = BucketDeferredRequests(queuedCount, g_deferredRequests, (void**)list);
    g_vifPacketWriter.registerCount = 1;
    CloseDmaTag(&g_vifPacketWriter);
    for (s32 i = 0; i < count; i++) {
        ((void (*)(DeferredRequest*))list[i]->callback)(list[i]);
    }
    BeginDmaTag(&g_vifPacketWriter);
    if (count == 0) {
        WriteVifDirect(&g_vifPacketWriter, SCREEN_CLEAR_PACKET_QWORDS, g_screenClearPacketA, 0);
    }
    *(DeferredRequest**)g_nextDeferredRequest = 0;
}

// Writes a flat-coloured rectangle sprite from (x0, y0) to (x1, y1) in screen coordinates and an
// RGBA colour to the GS packet, alpha-blended unless the alpha is 255.
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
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
// group markers the function that prepares that group (basic, flushed, without camera, standard,
// alternate block or unzoomed), and sets each marker's word at 0x08 to -1. Runs once at start-up
// (g_startupInitializers).
void InitGroupMarkers(void)
{
    PacketWriter writer;
    GroupMarker* rows;
    s32 i;

    // The GIF tag of the projection constants: textured, fogged, blended gouraud fans of
    // coordinates, colour and position.
    InitGifPacket(&writer);
    UsePacketBufferMemory(&writer, 1, g_projectionExtraConstants);
    ReserveGifPackedData(&writer, GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_TEXTURED | GS_PRIM_FOG | GS_PRIM_BLEND, 0, 3,
                         GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2), 0);
    rows = g_groupMarkers;

    rows[0].handler = PrepareBasicGroup;
    rows[1].handler = PrepareFlushedGroup;
    rows[2].handler = PrepareGroupWithoutCamera;
    rows[3].handler = PrepareStandardGroup;
    rows[4].handler = PrepareStandardGroup;
    rows[5].handler = PrepareAlternateBlockGroup;
    rows[6].handler = PrepareStandardGroup;
    rows[7].handler = PrepareStandardGroup;
    rows[8].handler = PrepareStandardGroup;
    rows[9].handler = PrepareAlternateBlockGroup;
    // Rows 12, 11, 10 in retail's store order (written 10 to 12 the stores move).
    rows[12].handler = PrepareStandardGroup;
    rows[11].handler = PrepareStandardGroup;
    rows[10].handler = PrepareStandardGroup;
    rows[13].handler = PrepareStandardGroup;
    rows[14].handler = PrepareAlternateBlockGroup;
    rows[15].handler = PrepareAlternateBlockGroup;
    rows[16].handler = PrepareStandardGroup;
    rows[17].handler = PrepareUnzoomedGroup;

    for (i = GROUP_MARKER_COUNT - 1; i >= 0; i--) {
        g_groupMarkers[i].f08 = -1;
    }
}
