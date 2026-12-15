// SPDX-License-Identifier: CC0-1.0
// The MPEG library's bit reader over a ring buffer (src/sdk/mpeg_bit_reader.cpp), which the
// demultiplexer (src/sdk/mpeg_demultiplexer.cpp) reads its streams with. Written for this project
// from what the game's code does.
#ifndef MPEG_BIT_READER_H
#define MPEG_BIT_READER_H

#include "common.h"

// The 64-bit window of bits not yet consumed, the byte the count of consumed bits starts from,
// the next byte to load, how many bits of the window are loaded, the count of bits consumed, and
// the ring buffer (its start, end and size).
struct BitReader {
    u64 window;
    u32 origin;
    u32 next;
    u32 loaded;
    u64 consumed;
    u32 bufStart;
    u32 bufEnd;
    u32 bufSize;
};

typedef char check_BitReader[sizeof(BitReader) == 0x30 ? 1 : -1];

#endif
