// SPDX-License-Identifier: CC0-1.0
// The IPU library's transfers, from 0x2117D0 to 0x211B40, built whole (config/us/files.tsv): the
// start of a transfer from the IPU (StartIpuOutputTransfer, DMA channel 3) and to it (StartIpuInputTransfer,
// channel 4), each with the DMA suspended while its control register is written, the saving of
// both channels' state (SaveIpuDmaChannels) and its restoring (RestoreIpuDmaChannels), which the MPEG library
// calls around a picture, and the wait for the IPU (SyncIpu). No data. Its end is chosen:
// src/lib/ipu_reset.cpp has its own copy of StartIpuInputTransfer, so the boundary is at 0x211AD8 or
// 0x211B40; this file ends at the second, with each file's helpers first. Its start is chosen
// too: the MPEG library's bit reader before it (InitBitReader to GetPositionAhead) is called only
// by the MPEG library and uses no IPU register, so its own file ends here; the data can't
// decide. Written for this project from retail's code.
#include "common.h"
#include "mpeg_decoder.h"

extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);

// EE hardware registers (public PS2 hardware documentation): the IPU's command, control and bit
// position registers, the two IPU DMA channels (3 = from the IPU, 4 = to it) and the DMA
// controller's enable registers.
#define IPU_CMD (*(volatile u32*)0x10002000)
#define IPU_CTRL (*(volatile u32*)0x10002010)
#define IPU_CTRL_SIGNED (*(volatile s32*)0x10002010) // bit 31 (BUSY) is the sign
#define IPU_BP (*(volatile u32*)0x10002020)
#define DMA_FROM_IPU_CHCR (*(volatile u32*)0x1000B000)
#define DMA_FROM_IPU_MADR (*(volatile u32*)0x1000B010)
#define DMA_FROM_IPU_QWC (*(volatile u32*)0x1000B020)
#define DMA_TO_IPU_CHCR (*(volatile u32*)0x1000B400)
#define DMA_TO_IPU_MADR (*(volatile u32*)0x1000B410)
#define DMA_TO_IPU_QWC (*(volatile u32*)0x1000B420)
#define DMA_TO_IPU_TADR (*(volatile u32*)0x1000B430)
#define DMA_ENABLER (*(volatile u32*)0x1000F520)
#define DMA_ENABLEW (*(volatile u32*)0x1000F590)

#define DMA_ENABLE_SUSPEND 0x10000 // D_ENABLEW bit 16: suspends every DMA channel
#define DMA_CHCR_START 0x100       // D_CHCR STR
#define DMA_CHCR_DIR_FROM_MEMORY 1 // D_CHCR DIR (written with STR clear: stops the channel)
#define IPU_CTRL_FIFO_COUNTS 0xF0  // IPU_CTRL OFC: quadwords waiting in the output FIFO
#define IPU_BP_BIT_OFFSET 0x7F     // IPU_BP BP: bit offset in the current quadword

// Starts DMA channel 3 (from the IPU) with the DMA suspended while its control register is written.
void StartIpuOutputTransfer(u32 control)
{
    DisableInterrupts();
    DMA_ENABLEW = DMA_ENABLER | DMA_ENABLE_SUSPEND;
    DMA_FROM_IPU_CHCR = control;
    DMA_ENABLEW = DMA_ENABLER & ~DMA_ENABLE_SUSPEND;
    EnableInterrupts();
}

// Starts DMA channel 4 (to the IPU) the same way.
void StartIpuInputTransfer(u32 control)
{
    DisableInterrupts();
    DMA_ENABLEW = DMA_ENABLER | DMA_ENABLE_SUSPEND;
    DMA_TO_IPU_CHCR = control;
    DMA_ENABLEW = DMA_ENABLER & ~DMA_ENABLE_SUSPEND;
    EnableInterrupts();
}

// Stops the IPU's two DMA channels and saves their state (SaveMpegDmaState calls it): the input
// channel first, then, once the IPU's output FIFO has drained, the output channel and the IPU's own
// registers.
void SaveIpuDmaChannels(IpuDmaState* out)
{
    StartIpuInputTransfer(DMA_CHCR_DIR_FROM_MEMORY);
    out->inAddress = DMA_TO_IPU_MADR;
    out->inTagAddress = DMA_TO_IPU_TADR;
    out->inCount = DMA_TO_IPU_QWC;
    out->inControl = DMA_TO_IPU_CHCR;
    while ((IPU_CTRL & IPU_CTRL_FIFO_COUNTS) != 0) {
    }
    StartIpuOutputTransfer(0);
    out->outAddress = DMA_FROM_IPU_MADR;
    out->outCount = DMA_FROM_IPU_QWC;
    out->outControl = DMA_FROM_IPU_CHCR;
    out->bitPosition = IPU_BP;
    out->control = IPU_CTRL;
}

// Waits while the IPU is busy.
static inline void WaitIpuIdle(void)
{
    while (IPU_CTRL_SIGNED < 0) {
    }
}

// Restores the state of the IPU's two DMA channels and restarts them (RestoreMpegDmaState calls
// it).
void RestoreIpuDmaChannels(IpuDmaState* state)
{
    // The input channel resumes from the quadwords still queued in the IPU's input FIFO (IPU_BP's
    // IFC and FP fields), which go back into the transfer
    u32 bitPosition = (u32)state->bitPosition;
    u32 bitOffset = bitPosition & IPU_BP_BIT_OFFSET;
    u32 queued = ((bitPosition >> 16) & 3u) + ((bitPosition >> 8) & 0xFu);
    s32 inAddress = state->inAddress - (s32)(queued << 4);
    s32 inCount = state->inCount + (s32)queued;

    // Restart the output channel where it stopped
    if (state->outAddress != 0 && state->outCount != 0) {
        DMA_FROM_IPU_MADR = state->outAddress;
        DMA_FROM_IPU_QWC = state->outCount;
        StartIpuOutputTransfer(state->outControl | DMA_CHCR_START);
    }
    // Put the bit decoder back at the saved bit offset (command 0, BCLR), waiting for the IPU
    // around it
    WaitIpuIdle();
    IPU_CMD = bitOffset;
    WaitIpuIdle();
    // Restart the input channel, if it had anything left
    if (inAddress == 0 || inCount == 0) {
        return;
    }
    DMA_TO_IPU_MADR = inAddress;
    DMA_TO_IPU_TADR = state->inTagAddress;
    DMA_TO_IPU_QWC = inCount;
    StartIpuInputTransfer(state->inControl | DMA_CHCR_START);
}

enum IpuSyncMode {
    IPU_SYNC_WAIT = 0,  // wait until the IPU is idle
    IPU_SYNC_QUERY = 1, // return 1 while it is busy
};

// Waits while the IPU is busy (IPU_SYNC_WAIT) or tells whether it is (IPU_SYNC_QUERY).
u32 SyncIpu(s32 mode, s32 unused)
{
    u32 busy = 0;
    switch (mode) {
    case IPU_SYNC_WAIT:
        WaitIpuIdle();
        busy = 0;
        break;
    case IPU_SYNC_QUERY:
        busy = IPU_CTRL >> 31;
        break;
    }
    return busy;
}
