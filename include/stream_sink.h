// SPDX-License-Identifier: CC0-1.0
// Where a ring buffer's bytes go (DrainRingBuffer): the movie player's audio ring in the IOP's memory
// and the IPU's input (movie_player.h).
#ifndef STREAM_SINK_H
#define STREAM_SINK_H

#include "common.h"

// Where a transfer's data goes. Put moves up to `size` bytes and returns how many it took; ReadsInPlace
// says whether the sink reads the bytes where they lie (a DMA from the ring's memory), so that they stay in
// use after Put.
class TransferSink {
public:
    virtual s32 Put(s32 size, u8* buf) = 0;
    virtual s32 ReadsInPlace() = 0;
};

#endif
