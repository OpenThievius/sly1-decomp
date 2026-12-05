// SPDX-License-Identifier: CC0-1.0
// PAL takes the character unsigned (andi 0xff instead of sign extension).
// Gives the radix a format conversion letter stands for: 2 for b or B, 8 for o, 16 for x, and 10
// for d, i, u and anything else.
s32 GetConversionRadix(u8 c)
{
    switch (c) {
    case 0x64:
    case 0x69:
    case 0x75:
        return 10;
    case 0x42:
    case 0x62:
        return 2;
    case 0x6F:
        return 8;
    case 0x78:
        return 16;
    }
    return 10;
}
