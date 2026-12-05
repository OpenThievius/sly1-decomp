// SPDX-License-Identifier: CC0-1.0
// PAL takes the key as an unsigned 16-bit value and also matches it against a second table of u16
// keys, the words after g_fontEscapeKeys (where US keeps g_glyphUOffset).
extern s32 g_glyphUOffset;

Font* FindFontByKeyChar(s32 keyChar)
{
    u16 key = (u16)keyChar;
    s32 slot = 0;
    while (slot < FONT_SLOT_COUNT && key != (u8)g_fontEscapeKeys[slot] && key != ((u16*)&g_glyphUOffset)[slot]) {
        slot++;
    }
    if (slot < FONT_SLOT_COUNT) {
        return g_fonts[slot];
    }
    return 0;
}
