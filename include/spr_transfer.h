// SPDX-License-Identifier: CC0-1.0
// One of the two scratchpad transfer buffers (g_sprTransfers; g_sprTransferIndex picks the current one):
// a chain of up to 8 blocks sent into the scratchpad by DMA and sent back to memory, as the
// object properties, the point graph and the particle systems use it.
#ifndef SPR_TRANSFER_H
#define SPR_TRANSFER_H

#include "common.h"

// A DMA tag of a chain: two doublewords; StartToSprChain writes the first, one per block.
struct DmaTag { u64 lo; u64 hi; };

// SprTransfer::state.
enum SprTransferState {
    SPR_TRANSFER_DONE = 0,
    SPR_TRANSFER_SENT_IN = 1,       // the blocks are in the scratchpad
    SPR_TRANSFER_WORKING = 2,       // its parts or blocks are being worked on
    SPR_TRANSFER_SENDING_BACK = 3,  // on its way back to memory (StartFromSprChain)
};

// The blocks a scratchpad transfer's chain holds (SprTransfer::addrs, SprTransfer::sizes).
#define SPR_TRANSFER_BLOCK_CAPACITY 8

struct SprTransfer {
    DmaTag* tags;           // the chain's tags
    s32 base;               // the scratchpad address of the first block's tag
    u32 addrs[SPR_TRANSFER_BLOCK_CAPACITY]; // each block's address, after its 16-byte tag
    s32 sizes[SPR_TRANSFER_BLOCK_CAPACITY]; // each block's size, rounded up to 16
    s32 count;              // the number of blocks
    s32 state;              // 1 sent in, 3 sending back (StartFromSprChain), 2 while its parts or blocks are worked on, 0 done
};

#endif
