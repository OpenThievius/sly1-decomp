// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the key is an unsigned 16-bit character, and the glyph goes on PAL's 640 by 468.6 screen
// and its field.
FontGlyph* FindFontGlyph(Font* self, u16 key);

f32 DrawFontGlyph(f32 x, f32 y, Font* self, u16 key, u32 color, PacketWriter* writer)
{
    FontGlyph* glyph = FindFontGlyph(self, key);
    if (glyph != 0) {
        s32 texHeight = FontTextureHeight(self);
        f32 drawHeight = (f32)self->height * self->sy;
        f32 drawWidth = (f32)glyph->w * self->sx;
        f32 right = x + drawWidth;
        f32 bottom = y + drawHeight;
        if (0.0f <= right && x <= FONT_SCREEN_WIDTH && 0.0f <= bottom && y <= PAL_SCREEN_HEIGHT) {
            AddGifRegListFloat(writer, FontColorToGs(color), 0.0f);
            AddGifUvRegListEntry(writer, GS_TEXEL(glyph->u), GS_TEXEL(texHeight - glyph->v));
            AddGifXyzfRegListEntry(writer, PalScreenToGs::X(x), PalScreenToGs::Y(y), self->drawZ, 0);
            AddGifUvRegListEntry(writer, GS_TEXEL(glyph->u + glyph->w),
                                 GS_TEXEL(texHeight - (glyph->v + self->height)));
            AddGifXyzfRegListEntry(writer, PalScreenToGs::X(right), PalScreenToGs::Y(bottom), self->drawZ, 0);
        }
        return (f32)(glyph->w + 1) * self->sx;
    }
    return (f32)self->advance * self->sx;
}
