// SPDX-License-Identifier: CC0-1.0
// PAL: the second argument is zero-extended to 16 bits instead of sign-extended from 8
FontGlyph* FindFontGlyph(Font* a, u16 b);
s32 HasFontGlyph(Font* a, s32 b)
{
    return FindFontGlyph(a, (u16)b) != 0;
}
