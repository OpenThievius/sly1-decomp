// SPDX-License-Identifier: CC0-1.0
// PAL: reads the characters as unsigned bytes
s32 GetStringLength(const u8* s) { s32 length = 0; while (*s) { s++; length++; } return length; }
