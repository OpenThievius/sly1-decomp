// SPDX-License-Identifier: CC0-1.0
// The bit reader over a ring buffer that the MPEG demultiplexer reads its packs with
// (src/sdk/mpeg_bit_reader.cpp).
#ifndef MPEG_BIT_READER_H
#define MPEG_BIT_READER_H

#include "common.h"

struct BitReader {
    u64 window;             // the bits loaded and not yet consumed, from the top
    u8* origin;             // where the count of consumed bits starts
    u8* next;               // the next byte to load
    u32 loaded;             // how many bits of the window are loaded
    u64 consumed;           // how many bits have been consumed
    u8* bufStart;           // the ring buffer
    u8* bufEnd;
    u32 bufSize;
};

typedef char check_BitReader[sizeof(BitReader) == 0x30 ? 1 : -1];

#endif
