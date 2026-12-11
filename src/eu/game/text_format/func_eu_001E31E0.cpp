// SPDX-License-Identifier: CC0-1.0
// Only in PAL: whether a 16-bit character is a space: below 0x80 by the character class table's
// space flag (CHAR_CLASS_SPACE), otherwise only the ideographic space 0x3000.

// The full-width (ideographic) space.
#define WIDE_IDEOGRAPHIC_SPACE 0x3000

s32 IsWideCharSpace(s32 wide)
{
    u16 c = (u16)wide;
    if (c < 0x80) {
        return g_charClassFlags[c] & CHAR_CLASS_SPACE;
    }
    return c == WIDE_IDEOGRAPHIC_SPACE;
}
