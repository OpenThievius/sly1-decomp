// SPDX-License-Identifier: CC0-1.0
// Only in PAL: whether a 16-bit character is a digit: below 0x80 by the character class table's
// digit flag (4, PAL's table D_eu_0024FB49), otherwise the full-width digits 0xFF10 to 0xFF19 (the
// code plus 0xF0 below 10).
extern u8 D_eu_0024FB49[];
u32 IsWideCharDigit(s32 a0)
{
    u16 c = (u16)a0;
    if (c < 0x80) {
        return D_eu_0024FB49[c] & 4;
    }
    u16 d = (u16)(c + 0xF0);
    return d < 0xA;
}
