// SPDX-License-Identifier: CC0-1.0
// An inline copy of words, for the small blocks of a packet.
#ifndef WORD_COPY_H
#define WORD_COPY_H

#include "common.h"

// Copies count words: the odd ones first, then four at a time.
inline void CopyWords(void* to, void* from, s32 count)
{
    s32* dst = (s32*)to;
    s32* src = (s32*)from;
    s32 leftover = count & 3;
    s32 blockTotal = count - leftover;
    s32 i;
    for (i = 0; i < leftover; i++) {
        *dst++ = *src++;
    }
    for (i = 0; i < blockTotal; i += 4) {
        s32 a = src[0];
        s32 b = src[1];
        s32 c = src[2];
        s32 d = src[3];
        dst[0] = a;
        dst[1] = b;
        dst[2] = c;
        dst[3] = d;
        src += 4;
        dst += 4;
    }
}

#endif
