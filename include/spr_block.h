// SPDX-License-Identifier: CC0-1.0
// The spr block record.
#ifndef SPR_BLOCK_H
#define SPR_BLOCK_H

#include "common.h"
#include "spr_transfer.h"
#include "functions/object_properties.h"

// The address of block n of the current scratchpad transfer.
inline u32 CurrentSprTransferAddress(s32 n)
{
    return g_sprTransfers[g_sprTransferIndex].addrs[n];
}

#endif
