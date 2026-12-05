// SPDX-License-Identifier: CC0-1.0
// Only in PAL: whether a 16-bit character is a space: below 0x80 by the character class table's
// space flag (8, PAL's table D_eu_0024FB49), otherwise only the ideographic space 0x3000.
extern u8 D_eu_0024FB49[];

s32 IsWideCharSpace(u16 c)
{
    if (c < 0x80) {
        return D_eu_0024FB49[c] & 8;
    }
    return c == 0x3000;
}
