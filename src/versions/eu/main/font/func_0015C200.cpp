// SPDX-License-Identifier: CC0-1.0
// PAL takes the key as an unsigned 16-bit value and also matches it against the wide form of each
// escape key (g_fontEscapeWideKeys).
extern u16 g_fontEscapeWideKeys[];

Font* FindFontByKeyChar(s32 keyChar)
{
    u16 key = (u16)keyChar;
    s32 slot = 0;
    while (slot < FONT_SLOT_COUNT && key != (u8)g_fontEscapeKeys[slot] && key != g_fontEscapeWideKeys[slot]) {
        slot++;
    }
    if (slot < FONT_SLOT_COUNT) {
        return g_fonts[slot];
    }
    return 0;
}
