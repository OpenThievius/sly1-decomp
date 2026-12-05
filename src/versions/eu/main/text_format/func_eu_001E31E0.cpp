// SPDX-License-Identifier: CC0-1.0
// Only in PAL: whether a 16-bit character is a space: below 0x80 by the character class table's
// space flag (CHAR_CLASS_SPACE, PAL's table D_eu_0024FB49), otherwise only the ideographic space 0x3000.
extern u8 D_eu_0024FB49[];

// The full-width (ideographic) space.
#define WIDE_IDEOGRAPHIC_SPACE 0x3000

s32 IsWideCharSpace(u16 c)
{
    if (c < 0x80) {
        return D_eu_0024FB49[c] & CHAR_CLASS_SPACE;
    }
    return c == WIDE_IDEOGRAPHIC_SPACE;
}
