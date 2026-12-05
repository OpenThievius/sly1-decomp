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

// g_nextDeferredRequest points at the next free 128-byte entry of g_deferredRequests (1024 of them).
void QueueDeferredRequest(DeferredRequest* src)
{
    DeferredRequest* cur = *(DeferredRequest**)g_nextDeferredRequest;
    if ((u32)(cur - g_deferredRequests) < 0x400) {
        *(DeferredRequest**)g_nextDeferredRequest = cur + 1;
        *(DeferredRequest*)((u32)cur | 0x20000000) = *src;
    }
}

// Sort comparison for pointers to deferred requests: larger depth first, ties broken by address.
int CompareEntriesByValueDescending(DeferredRequest** a, DeferredRequest** b)
{
    DeferredRequest* left = *a;
    DeferredRequest* right = *b;
    if (right->depth < left->depth) return -1;
    if (left->depth < right->depth) return 1;
    return ((s32)left - (s32)right) >> 7;
}

// Sorts the frame's deferred draw requests by their group (0 to 17) into out: each non-empty
// group begins with that group's marker (when it has a handler) followed by its requests in
// order, and groups 4, 8, 13 and 1 are then heap sorted by value, descending. Gives the total
// count.
s32 BucketDeferredRequests(s32 n, DeferredRequest* items, void** out)
{
    s32 start[18];
    s32 pos[18];
    s32 cnt[18];
    s32 j;
    s32 i;
    // Count the requests of each group
    for (i = 0; i < 18; i++) cnt[i] = 0;
    for (j = 0; j < n; j++) cnt[items[j].group]++;
    // Turn the counts into each group's start in out, after its marker; cnt[i] becomes the end
    // of group i
    pos[0] = 0;
    if (cnt[0] > 0 && g_groupMarkers[0].handlerWord != 0) {
        out[0] = &g_groupMarkers[0];
        pos[0] = 1;
        cnt[0]++;
    }
    start[0] = pos[0];
    for (i = 1; i < 18; i++) {
        pos[i] = cnt[i - 1];
        if (cnt[i] > 0 && g_groupMarkers[i].handlerWord != 0) {
            out[pos[i]] = &g_groupMarkers[i];
            pos[i]++;
        }
        cnt[i] += pos[i];
        start[i] = pos[i];
    }
    // Scatter the requests into their groups, in order
    for (j = 0; j < n; j++, items++) {
        s32 b = items->group;
        out[start[b]++] = items;
    }
    // Sort four of the groups by depth, deepest first
    {
        s32 c = cnt[4] - pos[4];
        HeapSortRecords(&out[pos[4]], c, 4, (SortCompareFn)CompareEntriesByValueDescending);
    }
    {
        s32 c = cnt[8] - pos[8];
        HeapSortRecords(&out[pos[8]], c, 4, (SortCompareFn)CompareEntriesByValueDescending);
    }
    {
        s32 c = cnt[13] - pos[13];
        HeapSortRecords(&out[pos[13]], c, 4, (SortCompareFn)CompareEntriesByValueDescending);
    }
    {
        s32 c = cnt[1] - pos[1];
        HeapSortRecords(&out[pos[1]], c, 4, (SortCompareFn)CompareEntriesByValueDescending);
    }
    return cnt[17];
}

// Per-frame walk of the world's three lists: calls the draw hook of each object in the first two
// (resetting the deferred request cursor first) and updates each colour fade of the third.
void RunWorldFrameLists(World* self, void* camera)
{
    ListFrame startFrame;
    ListFrame stepFrame;
    ListFrame fadeFrame;
    // The draw hook of each object waiting to start (the deferred requests start empty)
    s32 e = (s32)&self->pendingStarts;
    startFrame.link = (u8*)e;
    startFrame.list = (void*)e;
    s32 old = (s32)g_activeListFrames;
    s32 link = ((ObjectList*)e)->offset;
    *(s32*)g_nextDeferredRequest = (s32)g_deferredRequests;
    g_activeListFrames = &startFrame;
    startFrame.prev = (ListFrame*)old;
    startFrame.offset = link;
    s32 h = *(s32*)e;
    startFrame.link = (u8*)(h + link);
    s32 n = h;
    while (n != 0) {
        ColorFade* node = (ColorFade*)n;
        ((DrawHook*)node->obj)[40](node, camera, 0);
        s32 nx = *(s32*)startFrame.link;
        startFrame.link = (u8*)(nx + startFrame.offset);
        n = nx;
    }
    // The draw hook of each stepped root object
    s32 e2 = (s32)&self->steppedRootObjects;
    s32 old2 = (s32)g_activeListFrames;
    stepFrame.link = (u8*)e2;
    stepFrame.list = (void*)e2;
    s32 link2 = *(s32*)(e2 + 8);
    g_activeListFrames = &stepFrame;
    stepFrame.prev = (ListFrame*)old2;
    s32 h2 = *(s32*)&self->steppedRootObjects;
    stepFrame.offset = link2;
    stepFrame.link = (u8*)(h2 + link2);
    n = h2;
    while (n != 0) {
        ColorFade* node = (ColorFade*)n;
        ((DrawHook*)node->obj)[40](node, camera, 0);
        s32 nx = *(s32*)stepFrame.link;
        stepFrame.link = (u8*)(nx + stepFrame.offset);
        n = nx;
    }
    // The running colour fades
    s32 e3 = (s32)&self->runningColorFades;
    s32 old3 = (s32)g_activeListFrames;
    s32 link3 = *(s32*)(e3 + 8);
    fadeFrame.prev = (ListFrame*)old3;
    g_activeListFrames = &fadeFrame;
    fadeFrame.list = (void*)e3;
    s32 h3 = *(s32*)&self->runningColorFades;
    fadeFrame.offset = link3;
    fadeFrame.link = (u8*)(h3 + link3);
    n = h3;
    while (n != 0) {
        UpdateColorFade((ColorFade*)n);
        s32 nx = *(s32*)fadeFrame.link;
        fadeFrame.link = (u8*)(nx + fadeFrame.offset);
        n = nx;
    }
    g_activeListFrames = startFrame.prev;
}

// Once per run of the flag, sends the projection constants (scale, offset, extra constants and a
// world field) to the VU in one DMA packet; later calls do nothing.
void UploadProjectionConstants(void)
{
    if (*(s32*)g_projectionConstantsUploaded == 0) {
        *(s32*)g_projectionConstantsUploaded = 1;
        void* obj = &g_vifPacketWriter;
        BeginDmaTag((PacketWriter*)obj);
        WriteVifBaseOffset((PacketWriter*)obj, 0, 0);
        CopyWordsToWriter((PacketWriter*)obj, 8, 1, (u32*)g_projectionScale, 0);
        CopyWordsToWriter((PacketWriter*)obj, 8, 1, (u32*)g_projectionOffset, 1);
        CopyWordsToWriter((PacketWriter*)obj, 0xC, 1, (u32*)g_projectionExtraConstants, 0xC);
        CopyWordsToWriter((PacketWriter*)obj, 4, 1, (u32*)&g_currentWorld->lightingParamB, 3);
        CloseDmaTag((PacketWriter*)obj);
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

// Sends the 0x2C-word screen clear packet to the GIF the first time, and again (after a flush)
// when the current flag was cleared since; otherwise does nothing.
void UploadGroupConstants(void)
{
    if (g_groupConstantsUploaded == 0) {
        void* self = &g_vifPacketWriter;
        BeginDmaTag((PacketWriter*)self);
        WriteVifDirect((PacketWriter*)self, 0x2C, g_screenClearPacketA, 0);
        CloseDmaTag((PacketWriter*)self);
        g_groupConstantsUploaded = 1;
        g_groupConstantsCurrent = 1;
    } else if (g_groupConstantsCurrent == 0) {
        void* self = &g_vifPacketWriter;
        BeginDmaTag((PacketWriter*)self);
        WriteVifFlush((PacketWriter*)self);
        WriteVifDirect((PacketWriter*)self, 0x2C, g_screenClearPacketB, 0);
        CloseDmaTag((PacketWriter*)self);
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
    void* self = &g_vifPacketWriter;
    AddDmaRefTagIfChanged(self, g_groupMicroprogram, g_groupMicroprogramEnd);
    g_groupConstantsUploaded = 1;
    g_buildFrame->hasMaskedImages = 1;
    BeginDmaTag((PacketWriter*)self);
    WriteVifFlushA((PacketWriter*)self);
    CloseDmaTag((PacketWriter*)self);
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

// Prepares the last draw group: sends the group's microprogram and projection constants, the mask
// image upload when there is one, and the camera matrices with the zoom temporarily set to 1.0
// (restored afterwards).
void PrepareUnzoomedGroup(void)
{
    PacketWriter* self = &g_vifPacketWriter;
    AddDmaRefTagIfChanged(self, g_groupMicroprogram, g_groupMicroprogramEnd);
    UploadProjectionConstants();
    UploadCameraOncePerFrame();

    if (g_currentWarpPage != 0) {
        void* v = g_maskImageUploads[g_currentWarpPage->slot];
        if (v != 0) {
            *(u64*)self->cur = ((u64)(u32)v << 32) | 0x50000000;
            self->cur = self->cur + 0x10;
        }
    }

    {
        Camera* o = g_camera;
        f32 keep20 = o->zoom;
        f32 keep21 = o->zoomGoal;
        SnapCameraZoom(o, 1.0f);
        WriteCameraMatricesPacket(g_camera);
        SnapCameraZoom(g_camera, keep20);
        g_camera->zoomGoal = keep21;
    }
}

// The caller passes the camera too, unused here; the world goes on to UploadLightVolumes. The
// four words at g_groupConstantsUploaded are cleared in address order.
void SubmitDeferredRequests(World* world, void* camera)
{
    DeferredRequest* list[0x412];
    UploadLightVolumes(world);
    s32 n = *(DeferredRequest**)g_nextDeferredRequest - g_deferredRequests;
    g_groupConstantsUploaded = 0;
    g_groupConstantsCurrent = 0;
    g_cameraUploadedThisFrame = 0;
    *(u32*)g_projectionConstantsUploaded = 0;
    g_vu1BufferBase = 0x214;
    s32 count = BucketDeferredRequests(n, g_deferredRequests, (void**)list);
    g_vifPacketWriter.registerCount = 1;
    CloseDmaTag(&g_vifPacketWriter);
    for (s32 i = 0; i < count; i++) {
        ((void (*)(DeferredRequest*))list[i]->callback)(list[i]);
    }
    BeginDmaTag(&g_vifPacketWriter);
    if (count == 0) {
        WriteVifDirect(&g_vifPacketWriter, 0x2C, g_screenClearPacketA, 0);
    }
    *(DeferredRequest**)g_nextDeferredRequest = 0;
}

// Writes a flat-coloured rectangle sprite from (x0, y0) to (x1, y1) in screen coordinates and an
// RGBA colour to the GS packet, alpha-blended unless the alpha is 255.
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
void WriteColoredSpritePacket(s32 r, s32 g, s32 b, s32 a, f32 x0, f32 y0, f32 x1, f32 y1, PacketWriter* p)
{
    u32 col;
    BeginGifTag(p, a <= 0xFE ? 0x46 : 6, 5, 0x441EE);
    col = (((a + 1) & 0x1FE) << 23) | (b << 16) | (g << 8) | r;
    AddGifRegisterWrite(p, 0x47, 0x31001);
    AddGifRegisterWrite(p, 0x42, 0x44);
    AddGifRgbaEntry(p, col);
    AddGifXyzfEntry(p, (s32)((x0 + 1728.0f) * 16.0f), (s32)((y0 * 0.45454547f + 1936.0f) * 16.0f), 0, 0);
    AddGifXyzfEntry(p, (s32)((x1 + 1728.0f) * 16.0f), (s32)((y1 * 0.45454547f + 1936.0f) * 16.0f), 0, 0);
}

// Sets up the draw groups: reserves a packet for the projection constants, gives each of the 18
// group markers the function that prepares that group (basic, flushed, without camera, standard,
// alternate block or unzoomed), and clears their words to -1.
void InitGroupMarkers(void)
{
    PacketWriter buf;
    GroupMarker* rows;
    s32* p;
    s32 i;

    InitGifPacket(&buf);
    UsePacketBufferMemory(&buf, 1, g_projectionExtraConstants);
    ReserveGifPackedData(&buf, 0x7D, 0, 3, 0x412, 0);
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
    rows[12].handler = PrepareStandardGroup;
    rows[11].handler = PrepareStandardGroup;
    rows[10].handler = PrepareStandardGroup;
    rows[13].handler = PrepareStandardGroup;
    rows[14].handler = PrepareAlternateBlockGroup;
    rows[15].handler = PrepareAlternateBlockGroup;
    rows[16].handler = PrepareStandardGroup;
    rows[17].handler = PrepareUnzoomedGroup;

    p = &g_groupMarkers[17].f08;
    i = 17;
    do {
        *p = -1;
        i--;
        p -= sizeof(GroupMarker) / sizeof(s32);
    } while (i >= 0);
}
