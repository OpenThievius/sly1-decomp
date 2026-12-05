// SPDX-License-Identifier: CC0-1.0
// PAL: reads the characters as unsigned bytes
// Gives the first place c occurs in s, or null.
char* FindCharInString(const char* s, s32 c)
{
    while (*(u8*)s != 0) {
        if (*(u8*)s == c) {
            return (char*)s;
        }
        s++;
    }
    return 0;
}
