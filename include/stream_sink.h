// SPDX-License-Identifier: CC0-1.0
// The movie player's data sink: a C++ class with two virtual methods, one sink for the IPU's input
// DMA channel (IpuDmaSink, virtual table g_dmaStreamSinkMethods) and one for the ring buffer in the
// IOP's memory read through the SIF (IopRingSink, g_ringStreamSinkMethods).
//
// DrainRingBuffer (src/game/ring_buffer.cpp) calls the sink through its virtual methods, and
// src/game/movie_player.cpp defines the two classes derived from it (include/movie_player.h).
// Both files share this one declaration, so a call through it reaches either class's method.
#ifndef STREAM_SINK_H
#define STREAM_SINK_H

#include "common.h"

// Where a transfer's data goes: two virtual methods, in their vtable order.
// Put moves up to `size` bytes and returns how many it took; ReadsInPlace says whether the sink
// reads the bytes where they lie (a DMA from the ring's memory), so that they stay in use after Put.
class TransferSink {
public:
    virtual s32 Put(s32 size, u8* buf) = 0;
    virtual s32 ReadsInPlace() = 0;
};

#endif
