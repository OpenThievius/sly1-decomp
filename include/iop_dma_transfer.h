// SPDX-License-Identifier: CC0-1.0
// One transfer of a DMA chain to the IOP's memory, which StartIopDma takes an array of. C and C++.
#ifndef IOP_DMA_TRANSFER_H
#define IOP_DMA_TRANSFER_H

#include "common.h"

typedef struct IopDmaTransfer {
    s32 src;        // the EE address
    s32 dst;        // the IOP address
    s32 size;       // in bytes
    s32 mode;       // 0, or IOP_TRANSFER_MODE_PACKET (command_channel.h)
} IopDmaTransfer;

#endif
