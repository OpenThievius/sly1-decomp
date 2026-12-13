// SPDX-License-Identifier: CC0-1.0
// The C library's substring search, its own object from 0x1F6880 to 0x1F68EC
// (layout/us/files.tsv): one function, word for word a member of the toolchain's libc.a built
// from a .c source. No data of its own. Retail pads it to 0x1F6900, where Sony's kernel library
// starts.
#include "common.h"

// The C library's substring search (strstr): returns the first place in text where pattern occurs, text
// itself when pattern is empty, or 0 when it does not occur.
char* FindSubstring(char* text, char* pattern)
{
    int offset;
    if (*text == 0) {
        if (*pattern) {
            return NULL;
        }
        return text;
    }
    while (*text) {
        offset = 0;
        while (1) {
            if (pattern[offset] == 0) {
                return text;
            }
            if (pattern[offset] != text[offset]) {
                break;
            }
            offset++;
        }
        text++;
    }
    return NULL;
}
