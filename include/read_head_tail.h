// SPDX-License-Identifier: CC0-1.0
// What an IOP service leaves in uncached memory when it ends a read into the EE's memory: the
// bytes of the destination's unaligned head and tail, which its DMA cannot write to cached
// memory itself, each with its count and the address it is copied to. The read's end handler
// copies them through the uncached address: the disc library's (CopyDiscReadTail, src/sdk/cdvd.c),
// the file client's (HandleFileReply, iop_file_client.cpp) and the memory card client's
// (CopyCardReadReply, memory_card_client.cpp). C and C++. Written for this project from
// the game's code.
#ifndef READ_HEAD_TAIL_H
#define READ_HEAD_TAIL_H

#include "common.h"

typedef struct ReadHeadTail {
    s32 headSize;       // 0x00
    s32 tailSize;       // 0x04
    u8* headDst;        // 0x08
    u8* tailDst;        // 0x0C
    u8 head[0x40];      // 0x10
    u8 tail[0x40];      // 0x50
} ReadHeadTail;

#endif
