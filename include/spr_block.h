// SPDX-License-Identifier: CC0-1.0
// The spr block record.
#ifndef SPR_BLOCK_H
#define SPR_BLOCK_H

#include "common.h"
#include "spr_transfer.h"
#include "functions/object_properties.h"

struct SprBlock {
    static u32 Of(s32 n)
    {
        return g_sprTransfers[g_sprTransferIndex].addrs[n];
    }
};

#endif
