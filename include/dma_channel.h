// SPDX-License-Identifier: CC0-1.0
// The registers of a DMA channel. GetDmaChannel (src/sdk/dma.c) gives a channel's. C and C++.
#ifndef DMA_CHANNEL_H
#define DMA_CHANNEL_H

#include "common.h"
#include "dma_mode.h"

// A channel's control register. ee_registers.h has the same fields as the DMA_CHCR_ bits.
typedef struct DmaChannelControl {
    u32 fromMemory : 1;
    u32 reserved1 : 1;
    u32 mode : 2;           // 1 for a chain
    u32 stackDepth : 2;
    u32 transferTags : 1;
    u32 tagInterrupts : 1;
    u32 running : 1;        // set to start a transfer; clear once it ends
    u32 reserved9 : 7;
    u32 tag : 16;           // the last tag's high half
} DmaChannelControl;

typedef struct DmaChannel {
    union {
        DmaChannelControl control;
        volatile s32 word;  // for a wait, which polls it until the hardware clears `running`
    } chcr;                 // 0x00
    u32 reserved04[3];
    u32 madr;               // 0x10: the memory address
    u32 reserved14[3];
    u32 qwc;                // 0x20: the quadwords left
    u32 reserved24[3];
    u32 tadr;               // 0x30: the next tag's address
    u32 reserved34[3];
    u32 asr0;               // 0x40: the return addresses of a chain's calls
    u32 reserved44[3];
    u32 asr1;               // 0x50
    u32 reserved54[11];
    u32 sadr;               // 0x80: the scratchpad address
} DmaChannel;

#endif
