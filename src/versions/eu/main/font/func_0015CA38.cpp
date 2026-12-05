// SPDX-License-Identifier: CC0-1.0
// PAL: the key is passed to FindFontGlyph zero-extended to 16 bits instead of sign-extended from 8.
FontGlyph* FindFontGlyph(Font* self, u16 key);
s32 HasFontGlyph(Font* self, s32 key)
{
    return FindFontGlyph(self, (u16)key) != 0;
}
