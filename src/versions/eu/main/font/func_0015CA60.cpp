// SPDX-License-Identifier: CC0-1.0
// PAL: the key is passed zero-extended to 16 bits
FontGlyph* FindFontGlyph(Font* self, u16 key);
f32 GetFontCharWidth(Font* self, s32 key)
{
    FontGlyph* glyph = FindFontGlyph(self, (u16)key);
    f32 x;
    f32 y;
    if (glyph == 0) {
        x = self->sx;
        y = (f32)self->advance;
    } else {
        x = (f32)(glyph->w + 1);
        y = self->sx;
    }
    return x * y;
}
