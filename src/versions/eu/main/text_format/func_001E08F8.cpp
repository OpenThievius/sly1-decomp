// SPDX-License-Identifier: CC0-1.0
// PAL reads the characters as unsigned bytes.
// Reads an optional minus sign and decimal digits from s into *out and gives how many characters
// were read.
s32 ParseSignedDecimal(u8* s, s32* out)
{
    u8* p = s;
    s32 sign = 1;
    s32 value = 0;
    s32 count = 0;

    if (*p == 0x2D) {
        sign = -1;
    }
    if (sign == -1) {
        p++;
        count = 1;
    }
    if ((u32)(*p - 0x30) < 10) {
        do {
            value = value * 10 + (*p - 0x30);
            p++;
            count++;
        } while ((u32)(*p - 0x30) < 10);
    }
    *out = value * sign;
    return count;
}
