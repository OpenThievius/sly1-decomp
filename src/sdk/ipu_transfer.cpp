// SPDX-License-Identifier: CC0-1.0
// The IPU library's transfers: starting and stopping the two DMA channels of the IPU, saving and
// restoring their state, and waiting for the IPU.
#include "common.h"
#include "mpeg_decoder.h"
#include "ee_registers.h"
#include "kernel_calls.h"
#include "functions/iop_reset.h"

// Sets the control register of the DMA channel out of the IPU, with all DMA suspended while it is
// written.
void StartIpuOutputTransfer(u32 control)
{
    DisableInterrupts();
    EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) | DMA_ENABLE_SUSPEND;
    EE_REGISTER(DMA_FROM_IPU_CHCR) = control;
    EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) & ~DMA_ENABLE_SUSPEND;
    EnableInterrupts();
}

// The same for the DMA channel into the IPU.
void StartIpuInputTransfer(u32 control)
{
    DisableInterrupts();
    EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) | DMA_ENABLE_SUSPEND;
    EE_REGISTER(DMA_TO_IPU_CHCR) = control;
    EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) & ~DMA_ENABLE_SUSPEND;
    EnableInterrupts();
}

// Stops the IPU's two DMA channels, the output one once the IPU's output FIFO has drained, and saves
// their state and the IPU's.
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

// Restores the state of the IPU and its two DMA channels and restarts the transfers that had anything
// left.
void RestoreIpuDmaChannels(IpuDmaState* state)
{
    // The quadwords the IPU had queued but not read are sent again.
    u32 bitPosition = state->bitPosition;
    u32 bitOffset = bitPosition & IPU_BP_BP;
    u32 queued = ((bitPosition >> IPU_BP_FP_SHIFT) & IPU_BP_FP_MASK) +
                 ((bitPosition >> IPU_BP_IFC_SHIFT) & IPU_BP_IFC_MASK);
    s32 inAddress = state->inAddress - (s32)(queued * 16);
    s32 inCount = state->inCount + (s32)queued;

    if (state->outAddress != 0 && state->outCount != 0) {
        EE_REGISTER(DMA_FROM_IPU_MADR) = state->outAddress;
        EE_REGISTER(DMA_FROM_IPU_QWC) = state->outCount;
        StartIpuOutputTransfer(state->outControl | DMA_CHCR_STR);
    }
    // Clear the input FIFO, going on from the saved bit of the next quadword.
    WaitIpuIdle();
    EE_REGISTER(IPU_CMD) = IPU_COMMAND_BCLR | bitOffset;
    WaitIpuIdle();
    if (inAddress == 0 || inCount == 0) {
        return;
    }
    EE_REGISTER(DMA_TO_IPU_MADR) = inAddress;
    EE_REGISTER(DMA_TO_IPU_TADR) = state->inTagAddress;
    EE_REGISTER(DMA_TO_IPU_QWC) = inCount;
    StartIpuInputTransfer(state->inControl | DMA_CHCR_STR);
}

// Waits while the IPU is busy (IPU_SYNC_WAIT) or tells whether it is (IPU_SYNC_QUERY).
u32 SyncIpu(s32 mode, s32)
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
