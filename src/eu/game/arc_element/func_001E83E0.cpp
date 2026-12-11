// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the arc's position and size 0x310 further on, and PAL's screen height, scale and center.

#define PAL_ARC_SCISSOR_FULL_SCREEN GS_SCISSOR(0, 639, 0, 255)

// Draw callback queued after the speaker's model, ending the mask DrawArcOutlinePacket began: over
// the element's box clipped to the screen it draws three sprites, depth only at 0, then depth only
// at the nearest where the destination alpha's top bit is set (where the model drew, since the
// outline packet cleared the box's alpha), then alpha 0x80 with the color kept; then the scissor
// goes back to the whole screen. Nothing is drawn when no point shows.
void EndArcMaskPacket(PalArcDrawRequest* request)
{
    PacketWriter buf;
    s32 first, last;
    PalPortraitArc* self = request->arc;
    GetArcVisibleRange(self, &first, &last);
    if (first == last) {
        return;
    }
    PushBackMemoryMark();
    InitGifPacket(&buf);
    AllocateTempPacketBuffer(&buf, 0x200);
    // The element's box clipped to the screen
    f32 screenOrigin = 0.0f;
    f32 screenRight = SCREEN_WIDTH;
    f32 screenBottom = PAL_SCREEN_HEIGHT;
    f32 left = screenOrigin >? self->x;
    f32 top = screenOrigin >? self->y;
    f32 boxRight = screenRight <? self->x + self->w;
    f32 boxBottom = screenBottom <? self->y + self->h;
    BeginGifTag(&buf, GS_PRIM_SPRITE, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&buf, GS_TEST_1, ARC_TEST_DEPTH_ONLY);
    s32 gsLeft = PalScreenToGs::X(left);
    s32 gsTop = PalScreenToGs::Y(top);
    AddGifXyzfEntry(&buf, gsLeft, gsTop, 0, 0);
    s32 gsRight = PalScreenToGs::X(boxRight);
    s32 gsBottom = PalScreenToGs::Y(boxBottom);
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
