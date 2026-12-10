// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the key is an unsigned 16-bit character, and the glyph goes on PAL's 640 by 468.6 screen
// and its field.
FontGlyph* FindFontGlyph(Font* self, u16 key);

void Font::DrawTurned(f32 x, f32 y, s32 key, u32 color, PacketWriter* writer)
{
    FontGlyph* glyph = FindFontGlyph(this, (u16)key);
    if (glyph != 0) {
        s32 texHeight = FontTextureHeight(this);
        f32 drawHeight = (f32)height * sy;
        f32 drawWidth = (f32)glyph->w * sx;
        f32 right = x + drawHeight;
        f32 bottom = y + drawWidth;
        if (0.0f <= right && x <= SCREEN_WIDTH && 0.0f <= bottom && y <= PAL_SCREEN_HEIGHT) {
            // The texture's corners, moved by half a texel
            s32 u0 = GS_TEXEL(glyph->u) + g_glyphUOffset;
            s32 v0 = GS_TEXEL(texHeight - glyph->v) + g_glyphVOffset;
            s32 u1 = GS_TEXEL(glyph->u + glyph->w) + g_glyphUOffset;
            s32 v1 = GS_TEXEL(texHeight - (glyph->v + height)) + g_glyphVOffset;
            // The GS state of Begin, but a triangle strip
            s32 uploaded = AddFontImagesToFrame(this, writer);
            BeginGifTag(writer, 6, 1, GIF_REG_AD);
            if (uploaded != 0) {
                AddGifRegisterWrite(writer, GS_TEXFLUSH, 0);
            }
            u64 test = FONT_DEFAULT_TEST;
            if (useTestWord != 0) {
                test = testWord;
            }
            AddGifRegisterWrite(writer, GS_TEST_1, test);
            AddGifRegisterWrite(writer, GS_ALPHA_1, GS_ALPHA_NORMAL);
            AddGifRegisterWrite(writer, GS_TEX0_1, texWordU);
            AddGifRegisterWrite(writer, GS_TEX1_1, FONT_TEX1);
            AddGifRegisterWrite(writer, GS_CLAMP_1, FONT_CLAMP);
            AddGifRegisterWrite(writer, GS_PRIM, FONT_STRIP_PRIM);
            // The four corners: the glyph's width runs up the screen from its bottom, its height
            // across
            BeginGifRegListTag(writer, 9, FONT_STRIP_REGS);
            AddGifRegListFloat(writer, FontColorToGs(color), 0.0f);
            AddGifUvRegListEntry(writer, u0, v0);
            s32 gsLeft = PalScreenToGs::X(x);
            s32 gsBottom = PalScreenToGs::Y(bottom);
            AddGifXyzfRegListEntry(writer, gsLeft, gsBottom, drawZ, 0);
            AddGifUvRegListEntry(writer, u1, v0);
            s32 gsTop = PalScreenToGs::Y(y);
            AddGifXyzfRegListEntry(writer, gsLeft, gsTop, drawZ, 0);
            AddGifUvRegListEntry(writer, u0, v1);
            s32 gsRight = PalScreenToGs::X(right);
            AddGifXyzfRegListEntry(writer, gsRight, gsBottom, drawZ, 0);
            AddGifUvRegListEntry(writer, u1, v1);
            AddGifXyzfRegListEntry(writer, gsRight, gsTop, drawZ, 0);
            End(0, &g_gsPacketWriter);
        }
    }
}
