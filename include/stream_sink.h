// SPDX-License-Identifier: CC0-1.0
// The movie player's data sink: a C++ class with two virtuals (GCC vtables g_dmaStreamSinkMethods, for the
// IPU's input DMA channel, and g_ringStreamSinkMethods, for the ring buffer in the IOP's memory read through
// the SIF; vptr at +0). Written for this project from what retail's code does
// (matching/config/us/tables.tsv, kinds.tsv).
//
// DrainRingBuffer (src/game/ring_buffer.cpp) calls the sink through its virtual methods, and
// src/game/movie_player.cpp defines the two classes derived from it (IopRingSink and IpuDmaSink,
// include/movie_player.h; their vtables and the Put/ReadsInPlace methods are compiler-generated,
// layout/us/generated.tsv). One declaration for both files: the compiler's own table is used
// everywhere, so the call is right with whatever layout the compiler gives it. On retail's
// compiler the entries are {s16 delta; s16 index; fn}, entry 0 being {offset-to-top, rtti} =
// {0, 0, 0}, and the virtual call adds the entry's delta to the sink.
#ifndef STREAM_SINK_H
#define STREAM_SINK_H

#include "common.h"

// Where a transfer's data goes: two virtual methods, which retail's vtables list in this order.
// Put moves up to `size` bytes and returns how many it took; ReadsInPlace says whether the sink
// reads the bytes where they lie (a DMA from the ring's memory), so that they stay in use after Put.
class TransferSink {
public:
    virtual s32 Put(s32 size, u8* buf) = 0;
    virtual s32 ReadsInPlace() = 0;
};

#endif
