// SPDX-License-Identifier: CC0-1.0
// PAL: the key is a 16-bit character (US a byte).
FontGlyph* FindFontGlyph(Font* self, u16 key)
{
    s32 wideKey = key;
    s32 high = self->glyphCount - 1;
    s32 low = 0;
    FontGlyph* glyphs;

    if (high >= 0) {
        glyphs = self->glyphs;
        do {
            s32 mid = (high + low) / 2;
            FontGlyph* glyph = (FontGlyph*)(mid * sizeof(FontGlyph) + (s32)glyphs);
            s32 diff = wideKey - glyph->key;
            if (diff == 0) {
                return glyph;
            }
            if (diff > 0) {
                low = mid + 1;
            } else {
                high = mid - 1;
            }
        } while (high >= low);
    }
    return 0;
}
