// SPDX-License-Identifier: CC0-1.0
// The blocks of the scratchpad transfer under way (g_sprTransfers).
#ifndef SPR_BLOCK_H
#define SPR_BLOCK_H

#include "common.h"
#include "spr_transfer.h"
#include "functions/object_properties.h"

// The scratchpad address of one of its blocks.
inline u32 CurrentSprTransferAddress(s32 block)
{
    return g_sprTransfers[g_sprTransferIndex].addrs[block];
}

#endif
