// SPDX-License-Identifier: CC0-1.0
// SprTransfer: one of the two scratchpad transfers (g_sprTransfers), each with half the scratchpad: a
// chain of blocks sent in by DMA, worked on and sent back, for object parts and particles.
#ifndef SPR_TRANSFER_H
#define SPR_TRANSFER_H

#include "common.h"

// The DMA tag of a block.
struct DmaTag { u64 lo; u64 hi; };

enum SprTransferState {
    SPR_TRANSFER_DONE = 0,
    SPR_TRANSFER_SENT_IN = 1,       // on its way into the scratchpad
    SPR_TRANSFER_WORKING = 2,       // its blocks are being worked on
    SPR_TRANSFER_SENDING_BACK = 3,  // on its way back to memory
};

#define SPR_TRANSFER_BLOCK_CAPACITY 8

struct SprTransfer {
    DmaTag* tags;           // one per block
    u32 base;               // the scratchpad address of the first block's tag
    u32 addrs[SPR_TRANSFER_BLOCK_CAPACITY]; // each block's address, after its 16-byte tag
    s32 sizes[SPR_TRANSFER_BLOCK_CAPACITY]; // each block's size, rounded up to 16
    s32 count;              // the blocks
    s32 state;              // a SprTransferState
};

#endif
