// SPDX-License-Identifier: CC0-1.0
// Written for this project from what the game's code does (ring_buffer.cpp works on it,
// movie_player.cpp keeps three).
#ifndef RING_BUFFER_H
#define RING_BUFFER_H

#include "common.h"

// The ring buffer the movie player streams through (StartMovieStream and its neighbors keep two):
// InitRingBuffer gives it its memory and size, FillRingBuffer writes into it from a reader,
// DrainRingBuffer hands what it holds to a sink, and ConsumeSpan gives back the space of what a
// sink has taken but not yet released.
struct RingBuffer {
    u8* buf;                // the memory (InitRingBuffer)
    s32 size;               // its size
    s32 writePos;           // where FillRingBuffer writes next
    s32 readPos;            // where DrainRingBuffer reads next
    s32 space;              // the bytes free to fill (the size at reset)
    s32 filled;             // the bytes filled and not drained yet
    s32 held;               // drained to a sink that reads them in place (ReadsInPlace: the IPU's DMA), until ConsumeSpan releases them
    s32 written;            // the bytes filled since the reset
};

typedef char check_RingBuffer[sizeof(RingBuffer) == 0x20 ? 1 : -1];

#endif
