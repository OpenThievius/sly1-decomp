// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the key is an unsigned 16-bit character, and the glyph goes on PAL's 640 by 468.6 screen
// and its field; the half-texel offsets are PAL's own words.
FontGlyph* FindFontGlyph(Font* self, u16 key);
extern s32 D_eu_00263564;
extern s32 D_eu_00263568;

void DrawFontGlyphTurned(Font* self, u16 key, u32 color, PacketWriter* writer, f32 x, f32 y)
{
    FontGlyph* glyph = FindFontGlyph(self, key);
    if (glyph != 0) {
        s32 texHeight = FontTextureHeight(self);
        f32 drawHeight = (f32)self->height * self->sy;
        f32 drawWidth = (f32)glyph->w * self->sx;
        f32 right = x + drawHeight;
        f32 bottom = y + drawWidth;
        if (0.0f <= right && x <= FONT_SCREEN_WIDTH && 0.0f <= bottom && y <= PAL_SCREEN_HEIGHT) {
            // The texture's corners, moved by half a texel
            s32 u0 = GS_TEXEL(glyph->u) + D_eu_00263564;
            s32 v0 = GS_TEXEL(texHeight - glyph->v) + D_eu_00263568;
            s32 u1 = GS_TEXEL(glyph->u + glyph->w) + D_eu_00263564;
            s32 v1 = GS_TEXEL(texHeight - (glyph->v + self->height)) + D_eu_00263568;
            // The GS state of BeginFontDraw, but a triangle strip
            s32 uploaded = AddFontImagesToFrame(self, writer);
            BeginGifTag(writer, 6, 1, GIF_REG_AD);
            if (uploaded != 0) {
                AddGifRegisterWrite(writer, GS_TEXFLUSH, (u64)0);
            }
            u64 test = FONT_DEFAULT_TEST;
            if (self->useTestWord != 0) {
                test = self->testWord;
            }
            AddGifRegisterWrite(writer, GS_TEST_1, (u64)test);
            AddGifRegisterWrite(writer, GS_ALPHA_1, (u64)GS_ALPHA_NORMAL);
            AddGifRegisterWrite(writer, GS_TEX0_1, (u64)self->texWordU);
            AddGifRegisterWrite(writer, GS_TEX1_1, (u64)FONT_TEX1);
            AddGifRegisterWrite(writer, GS_CLAMP_1, (u64)FONT_CLAMP);
            AddGifRegisterWrite(writer, GS_PRIM, (u64)FONT_STRIP_PRIM);
            // The four corners: the glyph's width runs up the screen from its bottom, its height
            // across
            BeginGifRegListTag(writer, 9, FONT_STRIP_REGS);
            AddGifRegListFloat(writer, FontColorToGs(color), 0.0f);
            AddGifUvRegListEntry(writer, u0, v0);
            s32 gsLeft = PalScreenToGs::X(x);
            s32 gsBottom = PalScreenToGs::Y(bottom);
            AddGifXyzfRegListEntry(writer, gsLeft, gsBottom, self->drawZ, 0);
            AddGifUvRegListEntry(writer, u1, v0);
            s32 gsTop = PalScreenToGs::Y(y);
            AddGifXyzfRegListEntry(writer, gsLeft, gsTop, self->drawZ, 0);
            AddGifUvRegListEntry(writer, u0, v1);
            s32 gsRight = PalScreenToGs::X(right);
            AddGifXyzfRegListEntry(writer, gsRight, gsBottom, self->drawZ, 0);
            AddGifUvRegListEntry(writer, u1, v1);
            AddGifXyzfRegListEntry(writer, gsRight, gsTop, self->drawZ, 0);
            self->End(0, &g_gsPacketWriter);
        }
    }
}
