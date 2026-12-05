// SPDX-License-Identifier: CC0-1.0
// Only in PAL: whether a 16-bit character is a digit: below 0x80 by the character class table's
// digit flag (CHAR_CLASS_DIGIT, PAL's table D_eu_0024FB49), otherwise the full-width digits 0xFF10 to 0xFF19 (the
// code plus 0xF0 below 10).
extern u8 D_eu_0024FB49[];
u32 IsWideCharDigit(s32 wide)
{
    u16 c = (u16)wide;
    if (c < 0x80) {
        return D_eu_0024FB49[c] & CHAR_CLASS_DIGIT;
    }
    // c - 0xFF10 in 16 bits: below 10 for the full-width digits
    u16 digit = (u16)(c + 0xF0);
    return digit < 10;
}
