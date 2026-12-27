// SPDX-License-Identifier: CC0-1.0
// The ends of a read from the IOP. A transfer moves whole cache lines, so the service leaves the bytes
// that share their line with something else here, and the client copies them to their place when the read
// ends (the disc's, the files' and the memory card's clients). C and C++.
#ifndef READ_HEAD_TAIL_H
#define READ_HEAD_TAIL_H

#include "common.h"

typedef struct ReadHeadTail {
    s32 headSize;
    s32 tailSize;
    u8* headDst;
    u8* tailDst;
    u8 head[64];
    u8 tail[64];
} ReadHeadTail;

#endif
