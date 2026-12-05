// SPDX-License-Identifier: CC0-1.0
// PAL takes the character unsigned (andi 0xff instead of sign extension).
// Gives the radix a format conversion letter stands for: 2 for b or B, 8 for o, 16 for x, and 10
// for d, i, u and anything else.
s32 GetConversionRadix(u8 conv)
{
    switch (conv) {
    case 'd':
    case 'i':
    case 'u':
        return 10;
    case 'B':
    case 'b':
        return 2;
    case 'o':
        return 8;
    case 'x':
        return 16;
    }
    return 10;
}
