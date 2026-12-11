// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawLetterboxElement: the two black bands, their height the element's blend (0x54C) times
// PAL_LETTERBOX_HEIGHT, on PAL's 512-line screen.
void DrawLetterboxElement(ScreenElement* self)
{
    PacketWriter* gs = &g_gsPacketWriter;
    f32 barHeight = self->blend * PAL_LETTERBOX_HEIGHT;
    f32 bottomBarTop = SCREEN_HEIGHT - barHeight;
    BeginGifTag(gs, GS_PRIM_SPRITE, 7,
                GIF_REGS7(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(gs, GS_TEST_1, SCREEN_TEST_DEPTH_ONLY);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRgbaEntry(gs, 0x80000000u);   // black
    AddGifXyzfEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(0.0f), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(barHeight), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(bottomBarTop), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
}
