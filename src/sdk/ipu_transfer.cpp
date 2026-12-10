// SPDX-License-Identifier: CC0-1.0
// The IPU library's transfers, from 0x2117D0 to 0x211B40, built whole (layout/us/files.tsv): the
// start of a transfer from the IPU (StartIpuOutputTransfer, DMA channel 3) and to it (StartIpuInputTransfer,
// channel 4), each with the DMA suspended while its control register is written, the saving of
// both channels' state (SaveIpuDmaChannels) and its restoring (RestoreIpuDmaChannels), which the MPEG library
// calls around a picture, and the wait for the IPU (SyncIpu). No data. Its end is chosen:
// src/sdk/ipu_reset.cpp has its own copy of StartIpuInputTransfer, so the boundary is at 0x211AD8 or
// 0x211B40; this file ends at the second, with each file's helpers first. Its start is chosen
// too: the MPEG library's bit reader before it (InitBitReader to GetPositionAhead) is called only
// by the MPEG library and uses no IPU register, so its own file ends here; the data can't
// decide. Written for this project from retail's code.
#include "common.h"
#include "mpeg_decoder.h"
#include "ee_registers.h"

extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);

// Starts DMA channel 3 (from the IPU) with the DMA suspended while its control register is written.
void StartIpuOutputTransfer(u32 control)
{
    DisableInterrupts();
    EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) | DMA_ENABLE_SUSPEND;
    EE_REGISTER(DMA_FROM_IPU_CHCR) = control;
    EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) & ~DMA_ENABLE_SUSPEND;
    EnableInterrupts();
}

// Starts DMA channel 4 (to the IPU) the same way.
void StartIpuInputTransfer(u32 control)
{
    DisableInterrupts();
    EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) | DMA_ENABLE_SUSPEND;
    EE_REGISTER(DMA_TO_IPU_CHCR) = control;
    EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) & ~DMA_ENABLE_SUSPEND;
    EnableInterrupts();
}

// Stops the IPU's two DMA channels and saves their state (SaveMpegDmaState calls it): the input
// channel first, then, once the IPU's output FIFO has drained, the output channel and the IPU's own
// registers.
void SaveIpuDmaChannels(IpuDmaState* out)
{
    StartIpuInputTransfer(DMA_CHCR_FROM_MEMORY);
    out->inAddress = EE_REGISTER(DMA_TO_IPU_MADR);
    out->inTagAddress = EE_REGISTER(DMA_TO_IPU_TADR);
    out->inCount = EE_REGISTER(DMA_TO_IPU_QWC);
    out->inControl = EE_REGISTER(DMA_TO_IPU_CHCR);
    while ((EE_REGISTER(IPU_CTRL) & IPU_CTRL_OFC) != 0) {
    }
    StartIpuOutputTransfer(0);
    out->outAddress = EE_REGISTER(DMA_FROM_IPU_MADR);
    out->outCount = EE_REGISTER(DMA_FROM_IPU_QWC);
    out->outControl = EE_REGISTER(DMA_FROM_IPU_CHCR);
    out->bitPosition = EE_REGISTER(IPU_BP);
    out->control = EE_REGISTER(IPU_CTRL);
}

// Restores the state of the IPU's two DMA channels and restarts them (RestoreMpegDmaState calls
// it).
void RestoreIpuDmaChannels(IpuDmaState* state)
{
    // The input channel resumes from the quadwords still queued in the IPU's input FIFO (IPU_BP's
    // IFC and FP fields, 16 bytes a quadword), which go back into the transfer
    u32 bitPosition = (u32)state->bitPosition;
    u32 bitOffset = bitPosition & IPU_BP_BP;
    u32 queued = ((bitPosition >> IPU_BP_FP_SHIFT) & IPU_BP_FP_MASK) +
                 ((bitPosition >> IPU_BP_IFC_SHIFT) & IPU_BP_IFC_MASK);
    s32 inAddress = state->inAddress - (s32)(queued * 16);
    s32 inCount = state->inCount + (s32)queued;

    // Restart the output channel where it stopped
    if (state->outAddress != 0 && state->outCount != 0) {
        EE_REGISTER(DMA_FROM_IPU_MADR) = state->outAddress;
        EE_REGISTER(DMA_FROM_IPU_QWC) = state->outCount;
        StartIpuOutputTransfer(state->outControl | DMA_CHCR_STR);
    }
    // Put the bit decoder back at the saved bit offset (command 0, BCLR), waiting for the IPU
    // around it
    WaitIpuIdle();
    EE_REGISTER(IPU_CMD) = bitOffset;
    WaitIpuIdle();
    // Restart the input channel, if it had anything left
    if (inAddress == 0 || inCount == 0) {
        return;
    }
    EE_REGISTER(DMA_TO_IPU_MADR) = inAddress;
    EE_REGISTER(DMA_TO_IPU_TADR) = state->inTagAddress;
    EE_REGISTER(DMA_TO_IPU_QWC) = inCount;
    StartIpuInputTransfer(state->inControl | DMA_CHCR_STR);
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
        busy = EE_REGISTER(IPU_CTRL) >> 31;
        break;
    }
    return busy;
}
