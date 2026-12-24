// SPDX-License-Identifier: CC0-1.0
// The blocks of the scratchpad transfer under way (g_sprTransfers).
#ifndef SPR_BLOCK_H
#define SPR_BLOCK_H

#include "common.h"
#include "dma_channel.h"
#include "spr_transfer.h"
#include "functions/dma.h"
#include "functions/packet_writer.h"
#include "functions/spr_transfer.h"

// The scratchpad address of one of its blocks.
inline u32 CurrentSprTransferAddress(s32 block)
{
    return g_sprTransfers[g_sprTransferIndex].addrs[block];
}

// Waits until the other transfer's blocks are in the scratchpad, and makes it the current one.
inline void TakeSentSprTransfer()
{
    WaitDmaChannel(g_toSprChannel, DMA_WAIT_BLOCK, 0);
    g_sprTransferIndex = 1 - g_sprTransferIndex;
    g_sprTransfers[g_sprTransferIndex].state = SPR_TRANSFER_WORKING;
}

#endif
