// SPDX-License-Identifier: CC0-1.0
// Only in PAL: returns the length of a 16-bit zero-terminated string.
s32 GetWideStringLength(const u16* s)
{
    s32 length = 0;
    if (*s != 0) {
        do {
            s++;
            length++;
        } while (*s != 0);
    }
    return length;
}
