// SPDX-License-Identifier: CC0-1.0
// PAL: key is an unsigned 16-bit glyph, 576-line screen (468.6 limit, 0.5454 scale, 1920 offset)
FontGlyph* FindFontGlyph(Font* self, u16 key);

f32 DrawFontGlyph(f32 x, f32 y, Font* self, u16 key, u32 color, PacketWriter* writer)
{
    FontGlyph* glyph = FindFontGlyph(self, key);
    if (glyph != 0) {
        s32 shift = (s32)((self->texWordU >> 30) & 0xF);
        s32 texHeight = 1 << shift;
        f32 drawHeight = (f32)self->height * self->sy;
        f32 drawWidth = (f32)glyph->w * self->sx;
        f32 right = x + drawWidth;
        f32 bottom = y + drawHeight;
        if (0.0f <= right && x <= 640.0f && 0.0f <= bottom && y <= 468.61017f) {
            u32 tag = (color & 0xFFFFFF) | ((((color >> 24) + 1) & 0x1FE) << 23);
            AddGifRegListFloat(writer, tag, 0.0f);
            AddGifUvRegListEntry(writer, glyph->u << 4, (texHeight - glyph->v) << 4);
            AddGifXyzfRegListEntry(writer, (s32)((x + 1728.0f) * 16.0f),
                          (s32)((y * 0.5462963f + 1920.0f) * 16.0f), self->drawZ, 0);
            AddGifUvRegListEntry(writer, (glyph->u + glyph->w) << 4, (texHeight - (glyph->v + self->height)) << 4);
            AddGifXyzfRegListEntry(writer, (s32)((right + 1728.0f) * 16.0f),
                          (s32)((bottom * 0.5462963f + 1920.0f) * 16.0f), self->drawZ, 0);
        }
        return (f32)(glyph->w + 1) * self->sx;
    }
    return (f32)self->advance * self->sx;
}
