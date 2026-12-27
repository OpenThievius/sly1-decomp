// SPDX-License-Identifier: CC0-1.0
// The C library's search for a string in another.
#include "common.h"

// The first place in a text where a pattern is, or NULL (strstr).
char* FindSubstring(char* text, char* pattern)
{
    s32 i;
    if (*text == 0) {
        if (*pattern) {
            return NULL;
        }
        return text;
    }
    while (*text) {
        i = 0;
        for (;;) {
            if (pattern[i] == 0) {
                return text;
            }
            if (pattern[i] != text[i]) {
                break;
            }
            i++;
        }
        text++;
    }
    return NULL;
}
