// SPDX-License-Identifier: CC0-1.0
// PAL: reads the characters as unsigned bytes
// Gives the first place ch occurs in s, or null.
char* FindCharInString(const char* s, s32 ch)
{
    while (*(u8*)s != 0) {
        if (*(u8*)s == ch) {
            return (char*)s;
        }
        s++;
    }
    return 0;
}
