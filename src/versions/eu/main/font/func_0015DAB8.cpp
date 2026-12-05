// SPDX-License-Identifier: CC0-1.0
// PAL: the key is a 16-bit character (US a byte).
FontGlyph* FindFontGlyph(Font* self, u16 key)
{
    s32 k = key;
    s32 hi = self->glyphCount - 1;
    s32 lo = 0;
    FontGlyph* base;

    if (hi >= 0) {
        base = self->glyphs;
        do {
            s32 mid = (hi + lo) / 2;
            FontGlyph* glyph = (FontGlyph*)(mid * 8 + (s32)base);
            s32 diff = k - glyph->key;
            if (diff == 0) {
                return glyph;
            }
            if (diff > 0) {
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        } while (hi >= lo);
    }
    return 0;
}
