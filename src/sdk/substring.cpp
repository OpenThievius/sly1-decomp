// SPDX-License-Identifier: CC0-1.0
// The C library's substring search: one function, no data of its own.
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
