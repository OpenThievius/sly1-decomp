// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawLetterboxElement: the two black bands, their height the element's blend (0x54C) times
// PAL_LETTERBOX_HEIGHT, on PAL's 512-line screen.
extern u8 D_eu_00263590[];
void DrawLetterboxElement(PalScreenElement* self)
{
    PacketWriter* gs = (PacketWriter*)D_eu_00263590;
    f32 barHeight = self->blend * PAL_LETTERBOX_HEIGHT;
    f32 bottomBarTop = PAL_SCREEN_HEIGHT - barHeight;
    BeginGifTag(gs, GS_PRIM_SPRITE, 7,
                GIF_REGS7(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(gs, GS_TEST_1, SCREEN_TEST_DEPTH_ONLY);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRgbaEntry(gs, 0x80000000u);   // black
    AddGifXyzfEntry(gs, PalScreenToGs::X(0.0f), PalScreenToGs::Y(0.0f), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(gs, PalScreenToGs::X(SCREEN_WIDTH), PalScreenToGs::Y(barHeight), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(gs, PalScreenToGs::X(0.0f), PalScreenToGs::Y(bottomBarTop), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(gs, PalScreenToGs::X(SCREEN_WIDTH), PalScreenToGs::Y(PAL_SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
}
