// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the arc's fields 0x310 further on, and PAL's screen height, scale and centre.

#define PAL_ARC_SCREEN_HEIGHT 468.61017f
#define PAL_ARC_LINES_PER_UNIT 0.5462963f       // 256 lines / 468.6 units
#define PAL_GS_X(x) ((s32)(((x) + 1728.0f) * 16.0f))

// Draw callback of the arc's outline, queued before the held object: skips an empty visible
// range, sends the camera's matrices at the held object's zoom when the camera's differs, then
// over the element's box clipped to the screen sets the scissor, clears the depth to the nearest
// and the alpha to 0 while keeping the colour, and writes the outline's depth alone
// [inference: a mask the held object is drawn through].
void DrawArcOutlinePacket(PalArcDrawRequest* request)
{
    PacketWriter buf;
    s32 first, last;
    PalHeldItemSparkle* self = request->arc;
    GetArcVisibleRange(self, &first, &last);
    if (first == last) {
        return;
    }
    if (((PalBinocucomScreen*)&g_binocucomScreen)->state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        if (AreFloatsNearlyEqual(g_camera->zoom, ((ArcHeld*)self->current)->zoom, 1e-4f) == 0) {
            f32 zoom = g_camera->zoom;
            f32 zoomGoal = g_camera->zoomGoal;
            SnapCameraZoom(g_camera, ((ArcHeld*)self->current)->zoom);
            WriteCameraMatricesPacket(g_camera);
            SnapCameraZoom(g_camera, zoom);
            g_camera->zoomGoal = zoomGoal;
        }
    }
    PushBackMemoryMark();
    InitGifPacket(&buf);
    AllocateTempPacketBuffer(&buf, 0x100);
    f32 zero = 0.0f;
    f32 right = ARC_SCREEN_WIDTH;
    f32 bottom = PAL_ARC_SCREEN_HEIGHT;
    f32 left = zero >? self->x;
    f32 top = zero >? self->y;
    f32 boxRight = right <? self->x + self->w;
    f32 boxBottom = bottom <? self->y + self->h;
    // The scissor, in pixels and lines
    BeginGifTag(&buf, 0, 1, GIF_REG_AD);
    s32 pixelLeft = (s32)left;
    s32 pixelRight = (s32)boxRight - 1;
    top *= PAL_ARC_LINES_PER_UNIT;
    boxBottom *= PAL_ARC_LINES_PER_UNIT;
    s32 lineTop = (s32)top;
    s32 lineBottom = (s32)boxBottom - 1;
    AddGifRegisterWrite(&buf, GS_SCISSOR_1, GS_SCISSOR(pixelLeft, pixelRight, lineTop, lineBottom));
    // A sprite over the box: the nearest depth everywhere, alpha 0 with the colour kept
    BeginGifTag(&buf, GS_PRIM_SPRITE, 5, GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&buf, GS_TEST_1, ARC_TEST_DRAW_ALL);
    AddGifRegisterWrite(&buf, GS_ALPHA_1, ARC_ALPHA_KEEP_COLOR);
    AddGifRgbaEntry(&buf, 0);
    AddGifXyzfEntry(&buf, PAL_GS_X(left), (s32)((top + 1920.0f) * 16.0f), ARC_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&buf, PAL_GS_X(boxRight), (s32)((boxBottom + 1920.0f) * 16.0f), ARC_DEPTH_NEAREST, 0);
    // The outline as a strip that writes depth only
    BeginGifTag(&buf, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&buf, GS_TEST_1, ARC_TEST_DEPTH_ONLY);
    BeginGifTag(&buf, GS_PRIM_TRIANGLE_STRIP, 1, GIF_REG_XYZF2);
    WriteArcOutlineVertices(self, &buf, 0);
    EndGifPacket(&buf);
    BeginDmaTag(&g_vifPacketWriter);
    WriteVifFlushE(&g_vifPacketWriter);
    WriteVifDirectFromWriter(&g_vifPacketWriter, &buf);
    CloseDmaTag(&g_vifPacketWriter);
    PopBackMemoryMark();
}
