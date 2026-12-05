// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the arc's position and size 0x310 further on, and PAL's screen height, scale and centre.

#define PAL_ARC_SCREEN_HEIGHT 468.61017f
#define PAL_ARC_SCISSOR_FULL_SCREEN GS_SCISSOR(0, 639, 0, 255)

#define PAL_GS_X(x) ((s32)(((x) + 1728.0f) * 16.0f))
#define PAL_GS_Y(y) ((s32)(((y) * 0.5462963f + 1920.0f) * 16.0f))

// Draw callback queued after the held object: over the element's box clipped to the screen it
// draws three sprites that put back what the outline packet changed [inference]: depth 0, then the
// nearest depth where the alpha bit is set, then alpha 0x80 with the colour kept; then the scissor
// goes back to the whole screen. Nothing is drawn when no point shows.
void DrawArcTickPacket(PalArcDrawRequest* request)
{
    PacketWriter buf;
    s32 first, last;
    PalHeldItemSparkle* self = request->arc;
    GetArcVisibleRange(self, &first, &last);
    if (first == last) {
        return;
    }
    PushBackMemoryMark();
    InitGifPacket(&buf);
    AllocateTempPacketBuffer(&buf, 0x200);
    f32 zero = 0.0f;
    f32 right = ARC_SCREEN_WIDTH;
    f32 bottom = PAL_ARC_SCREEN_HEIGHT;
    f32 left = zero >? self->x;
    f32 top = zero >? self->y;
    f32 boxRight = right <? self->x + self->w;
    f32 boxBottom = bottom <? self->y + self->h;
    BeginGifTag(&buf, GS_PRIM_SPRITE, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&buf, GS_TEST_1, ARC_TEST_DEPTH_ONLY);
    s32 gsLeft = PAL_GS_X(left);
    s32 gsTop = PAL_GS_Y(top);
    AddGifXyzfEntry(&buf, gsLeft, gsTop, 0, 0);
    s32 gsRight = PAL_GS_X(boxRight);
    s32 gsBottom = PAL_GS_Y(boxBottom);
    AddGifXyzfEntry(&buf, gsRight, gsBottom, 0, 0);
    BeginGifTag(&buf, GS_PRIM_SPRITE, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&buf, GS_TEST_1, ARC_TEST_DEPTH_ONLY_MARKED);
    AddGifXyzfEntry(&buf, gsLeft, gsTop, ARC_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&buf, gsRight, gsBottom, ARC_DEPTH_NEAREST, 0);
    BeginGifTag(&buf, GS_PRIM_SPRITE | GS_PRIM_BLEND, 5, GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&buf, GS_TEST_1, ARC_TEST_COLOR_ONLY);
    AddGifRegisterWrite(&buf, GS_ALPHA_1, ARC_ALPHA_KEEP_COLOR);
    AddGifRgbaEntry(&buf, 0x80000000);
    AddGifXyzfEntry(&buf, gsLeft, gsTop, 0, 0);
    AddGifXyzfEntry(&buf, gsRight, gsBottom, 0, 0);
    BeginGifTag(&buf, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&buf, GS_SCISSOR_1, PAL_ARC_SCISSOR_FULL_SCREEN);
    EndGifPacket(&buf);
    BeginDmaTag(&g_vifPacketWriter);
    WriteVifFlushE(&g_vifPacketWriter);
    WriteVifDirectFromWriter(&g_vifPacketWriter, &buf);
    CloseDmaTag(&g_vifPacketWriter);
    PopBackMemoryMark();
}
