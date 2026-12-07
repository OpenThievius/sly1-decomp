// SPDX-License-Identifier: CC0-1.0
// PAL: the key is passed zero-extended to 16 bits.
FontGlyph* FindFontGlyph(Font* self, u16 key);
f32 Font::Width(s32 key)
{
    FontGlyph* glyph = FindFontGlyph(this, (u16)key);
    return glyph == 0 ? sx * (f32)advance : (f32)(glyph->w + 1) * sx;
}
