// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Writes a flat-coloured rectangle sprite from (x0, y0) to (x1, y1) in screen coordinates to the
// GS packet, alpha-blended unless the alpha is 255; PAL maps y onto its taller screen.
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
    AddGifXyzfEntry(writer, PalScreenToGs::X(x0), PalScreenToGs::Y(y0), 0, 0);
    AddGifXyzfEntry(writer, PalScreenToGs::X(x1), PalScreenToGs::Y(y1), 0, 0);
}
