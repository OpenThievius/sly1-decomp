// SPDX-License-Identifier: CC0-1.0
// PAL reads the characters as unsigned bytes.
// Reads an optional minus sign and decimal digits from text into *out and gives how many characters
// were read (a width or precision of a conversion).
s32 ParseSignedDecimal(u8* text, s32* out)
{
    u8* cursor = text;
    s32 sign = 1;
    s32 value = 0;
    s32 count = 0;

    // The two tests are retail's: one test that also steps past the '-' compiles differently
    if (*cursor == '-') {
        sign = -1;
    }
    if (sign == -1) {
        cursor++;
        count = 1;
    }
    // (An if around a do loop: a while loop compiles differently here.)
    if ((u32)(*cursor - '0') < 10) {
        do {
            value = value * 10 + (*cursor - '0');
            cursor++;
            count++;
        } while ((u32)(*cursor - '0') < 10);
    }
    *out = value * sign;
    return count;
}
