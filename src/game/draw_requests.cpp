// SPDX-License-Identifier: CC0-1.0
// The deferred draw requests of a frame: they are queued while the world's objects are walked,
// sorted into draw groups, and drawn group by group, after what the group needs has been sent to
// the VU. Also the writer of flat-colored rectangles (WriteColoredSpritePacket).
#include "common.h"
#include "functions/heap_sort.h"
#include "world.h"
#include "list_walk.h"
#include "camera.h"
#include "packet_writer.h"
#include "ee_registers.h"
#include "gs_display.h"
#include "gs_registers.h"
#include "screen_to_gs.h"
#include "draw_requests.h"
#include "deferred_request.h"
#include "gs_color.h"
#include "screen_flash.h"
#include "render_frame.h"
#include "warp_page.h"
#include "functions/screen_flash.h"
#include "functions/light_groups.h"
#include "functions/packet_writer.h"
#include "functions/render_frame.h"
#include "functions/vif_writer.h"
#include "functions/camera.h"
#include "functions/gif_writer.h"
#include "functions/placed_object_model.h"
#include "functions/material.h"
#include "functions/display.h"
#include "functions/draw_requests.h"
#include "functions/object_list.h"
#include "functions/screen_element.h"
#include "functions/world.h"
#include "shared_buffers.h"
#include "vif_packet_writer.h"
#include "vu_programs.h"

// What has been sent so far in the frame being built.
s32 g_projectionConstantsUploaded;
s32 g_colorCleared;
s32 g_depthCleared;
s32 g_cameraUploadedThisFrame;

SharedBuffers g_sharedBuffers;

// From clip space, after the divide by w, to the GS's coordinates (PROJECTION_BIAS): x and y around 2048 in 12.4
// fixed point, z around 2^22. The clip space's edges, -1 and 1, come out at PROJECTION_EXTENT of the way from the
// center to the ends of the range.
#define PROJECTION_EXTENT 0.99f
#define PROJECTION_CENTER_XY 32768.0f
#define PROJECTION_CENTER_Z 4194304.0f
f32 g_projectionScale[] = {
    PROJECTION_EXTENT * PROJECTION_CENTER_XY * PROJECTION_BIAS_UNIT,
    PROJECTION_EXTENT * PROJECTION_CENTER_XY * PROJECTION_BIAS_UNIT,
    PROJECTION_EXTENT * PROJECTION_CENTER_Z * PROJECTION_BIAS_UNIT,
    0.0f
};
f32 g_projectionOffset[] = {
    PROJECTION_CENTER_XY * PROJECTION_BIAS_UNIT + PROJECTION_BIAS,
    PROJECTION_CENTER_XY * PROJECTION_BIAS_UNIT + PROJECTION_BIAS,
    PROJECTION_CENTER_Z * PROJECTION_BIAS_UNIT + PROJECTION_BIAS,
    0.0f
};

DeferredQueue g_deferredQueue;
s32 g_clipperGifTag[4];                           // begins each triangle fan the VU's clipper draws
DeferredRequest g_drawGroupMarkers[DRAW_GROUP_COUNT];

// Queues a copy of a draw request for SubmitDeferredRequests; when the queue is full or closed the
// request is lost. The copy is written past the data cache.
void QueueDeferredRequest(DeferredRequest* request)
{
    DeferredRequest* slot = g_deferredQueue.next;
    if ((u32)(slot - g_sharedBuffers.render.deferredRequests) < DEFERRED_REQUEST_CAPACITY) {
        g_deferredQueue.next = slot + 1;
        *(DeferredRequest*)UNCACHED(slot) = *request;
    }
}

// Sort comparison of pointers to requests: the deeper one first, ties in the order they were queued.
s32 CompareRequestsByDepthDescending(void* a, void* b)
{
    DeferredRequest* left = *(DeferredRequest**)a;
    DeferredRequest* right = *(DeferredRequest**)b;
    if (right->depth < left->depth) {
        return -1;
    }
    if (left->depth < right->depth) {
        return 1;
    }
    return left - right;
}

// Sorts one group of the list by depth, deepest first.
static inline void SortGroupByDepth(DeferredRequest** out, s32* groupFirst, s32* groupEnd, s32 group)
{
    HeapSortRecords(&out[groupFirst[group]], groupEnd[group] - groupFirst[group], sizeof(DeferredRequest*),
                    CompareRequestsByDepthDescending);
}

// Lists the requests by draw group in out, each group that has any behind its marker, and returns
// how many entries that makes. Four of the groups are also sorted by depth, deepest first.
s32 SortRequestsIntoDrawGroups(s32 count, DeferredRequest* requests, DeferredRequest** out)
{
    s32 nextSlot[DRAW_GROUP_COUNT];
    s32 groupFirst[DRAW_GROUP_COUNT];
    s32 groupEnd[DRAW_GROUP_COUNT];
    s32 i;
    s32 j;

    // Count the requests of each group, in groupEnd for now.
    for (i = 0; i < DRAW_GROUP_COUNT; i++) {
        groupEnd[i] = 0;
    }
    for (j = 0; j < count; j++) {
        groupEnd[requests[j].group]++;
    }

    // Lay the groups out one after the other, each with its marker in front.
    groupFirst[0] = 0;
    if (groupEnd[0] > 0 && g_drawGroupMarkers[0].callback) {
        out[0] = &g_drawGroupMarkers[0];
        groupFirst[0] = 1;
        groupEnd[0]++;
    }
    nextSlot[0] = groupFirst[0];
    for (i = 1; i < DRAW_GROUP_COUNT; i++) {
        groupFirst[i] = groupEnd[i - 1];
        if (groupEnd[i] > 0 && g_drawGroupMarkers[i].callback) {
            out[groupFirst[i]] = &g_drawGroupMarkers[i];
            groupFirst[i]++;
        }
        groupEnd[i] += groupFirst[i];
        nextSlot[i] = groupFirst[i];
    }

    // Put the requests into their groups, in the order they were queued.
    for (j = 0; j < count; j++) {
        out[nextSlot[requests[j].group]++] = &requests[j];
    }

    SortGroupByDepth(out, groupFirst, groupEnd, DRAW_GROUP_SORTED_PARTS);
    SortGroupByDepth(out, groupFirst, groupEnd, DRAW_GROUP_SORTED_PARTS_LATE);
    SortGroupByDepth(out, groupFirst, groupEnd, DRAW_GROUP_TRANSLUCENT);
    SortGroupByDepth(out, groupFirst, groupEnd, DRAW_GROUP_BACKGROUND);
    return groupEnd[DRAW_GROUP_COUNT - 1];
}

// Opens the queue and has everything the world draws this frame queue its requests: the awake objects,
// the objects on the step clock and the screen flashes.
void QueueWorldDraws(World* self, Camera* camera)
{
    ListWalk active(&self->activeRoots);
    g_deferredQueue.next = g_sharedBuffers.render.deferredRequests;
    PlacedObject* node;
    while ((node = NextInList<PlacedObject>(&active))) {
        node->descriptor()->drawTree(node, camera, NULL);
    }
    ListWalk stepped(&self->stepClockRoots);
    while ((node = NextInList<PlacedObject>(&stepped))) {
        node->descriptor()->drawTree(node, camera, NULL);
    }
    ListWalk flashes(&self->runningScreenFlashes);
    ScreenFlash* flash;
    while ((flash = NextInList<ScreenFlash>(&flashes))) {
        UpdateScreenFlash(flash);
    }
}

// Sends the projection's constants, the clipper's GIF tag and the world's ambient levels to the VU,
// once a frame.
void UploadProjectionConstants(void)
{
    if (g_projectionConstantsUploaded == 0) {
        g_projectionConstantsUploaded = 1;
        VifWriter* writer = &g_vifPacketWriter;
        BeginDmaTag(writer);
        WriteVifBaseOffset(writer, 0, 0);
        WriteVifUnpack(writer, VIF_UNPACK_V3_32, 1, g_projectionScale, VU1_PROJECTION_SCALE);
        WriteVifUnpack(writer, VIF_UNPACK_V3_32, 1, g_projectionOffset, VU1_PROJECTION_OFFSET);
        WriteVifUnpack(writer, VIF_UNPACK_V4_32, 1, g_clipperGifTag, VU1_CLIP_GIF_TAG);
        WriteVifUnpack(writer, VIF_UNPACK_V2_32, 1, &g_currentWorld->ambientDarkLevel, VU1_LIGHTING_PARAMS);
        CloseDmaTag(writer);
    }
}

// Sends the camera's matrices, once a frame.
void UploadCameraOncePerFrame(void)
{
    if (g_cameraUploadedThisFrame == 0) {
        g_cameraUploadedThisFrame = 1;
        WriteCameraMatricesPacket(g_camera);
    }
}

// Clears the frame before the first group that needs it: color and depth, or depth only when the
// background was drawn first and covers the color.
void ClearFrameOnce(void)
{
    if (g_colorCleared == 0) {
        VifWriter* writer = &g_vifPacketWriter;
        BeginDmaTag(writer);
        WriteVifDirect(writer, SCREEN_CLEAR_PACKET_QWORDS, g_frameClearPacket, 0);
        CloseDmaTag(writer);
        g_colorCleared = 1;
        g_depthCleared = 1;
    } else if (g_depthCleared == 0) {
        VifWriter* writer = &g_vifPacketWriter;
        BeginDmaTag(writer);
        WriteVifFlush(writer);
        WriteVifDirect(writer, SCREEN_CLEAR_PACKET_QWORDS, g_depthClearPacket, 0);
        CloseDmaTag(writer);
        g_depthCleared = 1;
    }
}

// The textures that are drawn into need only the microprogram, since each brings its own constants.
void PrepareTextureTargetGroup(DeferredRequest* marker)
{
    AddDmaRefTagIfChanged(&g_vifPacketWriter, g_meshMicroprogram, g_meshMicroprogramEnd);
}

// The background, drawn in place of the color clear. It asks for the sky's images, which go over the memory of the
// depth buffer, cleared after this group: ActivateRenderFrame starts sending them through PATH3 as the frame is
// drawn, and the flush waits for them.
void PrepareBackgroundGroup(DeferredRequest* marker)
{
    UploadProjectionConstants();
    UploadCameraOncePerFrame();
    VifWriter* writer = &g_vifPacketWriter;
    AddDmaRefTagIfChanged(writer, g_meshMicroprogram, g_meshMicroprogramEnd);
    g_colorCleared = 1;
    g_buildFrame->needsSkyImages = 1;
    BeginDmaTag(writer);
    WriteVifFlushA(writer);
    CloseDmaTag(writer);
}

// The portrait. It brings a camera of its own, so the next group has to send the world's again.
void PreparePortraitGroup(DeferredRequest* marker)
{
    UploadProjectionConstants();
    ClearFrameOnce();
    AddDmaRefTagIfChanged(&g_vifPacketWriter, g_meshMicroprogram, g_meshMicroprogramEnd);
    g_cameraUploadedThisFrame = 0;
}

// The groups most model parts are in.
void PrepareStandardGroup(DeferredRequest* marker)
{
    UploadProjectionConstants();
    UploadCameraOncePerFrame();
    ClearFrameOnce();
    AddDmaRefTagIfChanged(&g_vifPacketWriter, g_meshMicroprogram, g_meshMicroprogramEnd);
}

// The groups the particle and outline program draws.
void PrepareParticleOutlineGroup(DeferredRequest* marker)
{
    UploadProjectionConstants();
    UploadCameraOncePerFrame();
    ClearFrameOnce();
    AddDmaRefTagIfChanged(&g_vifPacketWriter, g_particleOutlineMicroprogram, g_particleOutlineMicroprogramEnd);
}

// The group drawn at a fixed field of view, whatever the camera's. When a level has a map it also uploads
// the map's mask image.
void PrepareUnzoomedGroup(DeferredRequest* marker)
{
    VifWriter* writer = &g_vifPacketWriter;
    AddDmaRefTagIfChanged(writer, g_meshMicroprogram, g_meshMicroprogramEnd);
    UploadProjectionConstants();
    UploadCameraOncePerFrame();

    if (g_warpMenu.current) {
        void* maskUpload = g_warpPageImageUploads[g_warpMenu.current->episode];
        if (maskUpload) {
            VifPacketWriter::Call(writer, maskUpload);
        }
    }

    // Send the camera's matrices at the fixed field of view, then put its own back.
    f32 savedFieldOfView, savedGoal;
    OverrideFieldOfView(UNZOOMED_FIELD_OF_VIEW, &savedFieldOfView, &savedGoal);
    WriteCameraMatricesPacket(g_camera);
    RestoreFieldOfView(savedFieldOfView, savedGoal);
}

// Draws the frame's queued requests, group by group, and closes the queue until the next frame's
// walk. A frame with none is only cleared.
void SubmitDeferredRequests(World* world, Camera* unused)
{
    DeferredRequest* list[DEFERRED_REQUEST_CAPACITY + DRAW_GROUP_COUNT];
    UploadLightVolumes(world);
    s32 queuedCount = g_deferredQueue.next - g_sharedBuffers.render.deferredRequests;
    g_colorCleared = 0;
    g_depthCleared = 0;
    g_cameraUploadedThisFrame = 0;
    g_projectionConstantsUploaded = 0;
    g_vu1BufferBase = VU1_BUFFER_SECOND_BASE;
    s32 count = SortRequestsIntoDrawGroups(queuedCount, g_sharedBuffers.render.deferredRequests, list);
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

// Writes a flat rectangle in screen coordinates, whatever the depth; one that is not opaque is blended.
void WriteColoredSpritePacket(s32 red, s32 green, s32 blue, s32 alpha, f32 x0, f32 y0, f32 x1, f32 y1, GifWriter* writer)
{
    BeginGifTag(writer, alpha < 0xFF ? GS_PRIM_SPRITE | GS_PRIM_BLEND : GS_PRIM_SPRITE, 5,
                GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
    u32 color = HalvedAlphaBits(alpha) | (blue << 16) | (green << 8) | red;
    AddGifRegisterWrite(writer, GS_TEST_1, GS_TEST_COLOR_ONLY);
    AddGifRegisterWrite(writer, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRgbaEntry(writer, color);
    AddGifXyzfEntry(writer, ScreenToGs::X(x0), ScreenToGs::Y(y0), 0, 0);
    AddGifXyzfEntry(writer, ScreenToGs::X(x1), ScreenToGs::Y(y1), 0, 0);
}

// Sets up the clipper's GIF tag and gives each draw group's marker what prepares the group. Runs once,
// at startup.
void InitDrawGroupMarkers(void)
{
    // The clipper draws fans of textured, fogged and blended vertices.
    GifWriter writer;
    UsePacketBufferMemory(&writer, 1, g_clipperGifTag);
    ReserveGifPackedData(&writer,
                         GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_TEXTURED | GS_PRIM_FOG | GS_PRIM_BLEND, 0, 3,
                         GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2), NULL);

    g_drawGroupMarkers[DRAW_GROUP_TEXTURE_TARGETS].callback = PrepareTextureTargetGroup;
    g_drawGroupMarkers[DRAW_GROUP_BACKGROUND].callback = PrepareBackgroundGroup;
    g_drawGroupMarkers[DRAW_GROUP_PORTRAIT].callback = PreparePortraitGroup;
    g_drawGroupMarkers[DRAW_GROUP_PARTS].callback = PrepareStandardGroup;
    g_drawGroupMarkers[DRAW_GROUP_SORTED_PARTS].callback = PrepareStandardGroup;
    g_drawGroupMarkers[DRAW_GROUP_OUTLINES].callback = PrepareParticleOutlineGroup;
    g_drawGroupMarkers[DRAW_GROUP_VOLUMES].callback = PrepareStandardGroup;
    g_drawGroupMarkers[DRAW_GROUP_PARTS_LATE].callback = PrepareStandardGroup;
    g_drawGroupMarkers[DRAW_GROUP_SORTED_PARTS_LATE].callback = PrepareStandardGroup;
    g_drawGroupMarkers[DRAW_GROUP_OUTLINES_LATE].callback = PrepareParticleOutlineGroup;
    g_drawGroupMarkers[DRAW_GROUP_DEST_ALPHA_SURFACES].callback = PrepareStandardGroup;
    g_drawGroupMarkers[DRAW_GROUP_BELOW_SURFACE_PARTS].callback = PrepareStandardGroup;
    g_drawGroupMarkers[DRAW_GROUP_DEST_ALPHA_MASKS].callback = PrepareStandardGroup;
    g_drawGroupMarkers[DRAW_GROUP_TRANSLUCENT].callback = PrepareStandardGroup;
    g_drawGroupMarkers[DRAW_GROUP_TRANSLUCENT_ALTERNATE].callback = PrepareParticleOutlineGroup;
    g_drawGroupMarkers[DRAW_GROUP_PARTICLES].callback = PrepareParticleOutlineGroup;
    g_drawGroupMarkers[DRAW_GROUP_OVERLAY].callback = PrepareStandardGroup;
    g_drawGroupMarkers[DRAW_GROUP_UNZOOMED].callback = PrepareUnzoomedGroup;

    for (s32 i = 0; i < DRAW_GROUP_COUNT; i++) {
        g_drawGroupMarkers[i].group = DRAW_GROUP_NONE;
    }
}
