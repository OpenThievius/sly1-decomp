// SPDX-License-Identifier: CC0-1.0
// The ring buffers the movie player streams through (ring_buffer.cpp): FillRingBuffer writes into one
// from a source of bytes and DrainRingBuffer hands what it holds to a sink. A sink that reads the
// bytes in place keeps them held until ReleaseRingBufferBytes gives their space back.
#ifndef RING_BUFFER_H
#define RING_BUFFER_H

#include "common.h"

struct RingBuffer {
    u8* buf;                // the memory
    s32 size;               // its size
    s32 writePos;           // where to write next
    s32 readPos;            // where to read next
    s32 space;              // the bytes free to fill
    s32 filled;             // the bytes filled and not drained yet
    s32 held;               // the bytes drained to a sink that still reads them in place
    s32 written;            // the bytes filled since the reset
};

typedef char check_RingBuffer[sizeof(RingBuffer) == 0x20 ? 1 : -1];

#endif
