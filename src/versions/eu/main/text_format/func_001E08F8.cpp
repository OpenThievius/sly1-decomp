// SPDX-License-Identifier: CC0-1.0
// PAL reads the characters as unsigned bytes.
// Reads an optional minus sign and decimal digits from text into *out and gives how many characters
// were read (a width or precision of a conversion).
s32 ParseSignedDecimal(u8* text, s32* out)
{
    s32 sign = 1;
    s32 value = 0;
    s32 count = 0;

    if (*text == '-') {
        sign = -1;
    }
    if (sign == -1) {
        text++;
        count = 1;
    }
    if ((u32)(*text - '0') < 10) {
        do {
            value = value * 10 + (*text - '0');
            text++;
            count++;
        } while ((u32)(*text - '0') < 10);
    }
    *out = value * sign;
    return count;
}
