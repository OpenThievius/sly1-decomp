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

// Starts DMA channel 3 (from the IPU) with the DMA suspended while its control register is written.
void StartIpuOutputTransfer(u32 value)
{
    DisableInterrupts();
    *(volatile u32*)0x1000F590 = *(volatile u32*)0x1000F520 | 0x10000;
    *(volatile u32*)0x1000B000 = value;
    *(volatile u32*)0x1000F590 = *(volatile u32*)0x1000F520 & 0xFFFEFFFF;
    EnableInterrupts();
}

// Starts DMA channel 4 (to the IPU) the same way.
void StartIpuInputTransfer(u32 value)
{
    DisableInterrupts();
    *(volatile u32*)0x1000F590 = *(volatile u32*)0x1000F520 | 0x10000;
    *(volatile u32*)0x1000B400 = value;
    *(volatile u32*)0x1000F590 = *(volatile u32*)0x1000F520 & 0xFFFEFFFF;
    EnableInterrupts();
}

// Saves the state of the IPU's two DMA channels (SaveMpegDmaState calls it).
void SaveIpuDmaChannels(IpuDmaState* out)
{
    StartIpuInputTransfer(1);
    volatile u32* inAddressRegister = (volatile u32*)0x1000B410;
    out->inAddress = *inAddressRegister;
    out->inTagAddress = *(volatile u32*)0x1000B430;
    out->inCount = *(volatile u32*)0x1000B420;
    out->inControl = *(volatile u32*)0x1000B400;
    while ((*(volatile u32*)0x10002010 & 0xF0) != 0) {
    }
    StartIpuOutputTransfer(0);
    out->outAddress = *(volatile u32*)0x1000B010;
    out->outCount = *(volatile u32*)0x1000B020;
    out->outControl = *(volatile u32*)0x1000B000;
    out->bitPosition = *(volatile u32*)0x10002020;
    out->control = *(volatile u32*)0x10002010;
}

// Restores the state of the IPU's two DMA channels and restarts them (RestoreMpegDmaState calls
// it).
void RestoreIpuDmaChannels(IpuDmaState* state)
{
    // The input channel resumes from the quadwords still queued in the IPU's FIFO, which go back
    // into the transfer
    u32 bitPosition = (u32)state->bitPosition;
    u32 bitOffset = bitPosition & 0x7Fu;
    u32 queued = ((bitPosition >> 16) & 3u) + ((bitPosition >> 8) & 0xFu);
    s32 inAddress = state->inAddress - (s32)(queued << 4);
    s32 inCount = state->inCount + (s32)queued;

    // Restart the output channel where it stopped
    if (state->outAddress != 0) {
        if (state->outCount != 0) {
            *(volatile u32*)0x1000B010 = state->outAddress;
            *(volatile u32*)0x1000B020 = state->outCount;
            StartIpuOutputTransfer(state->outControl | 0x100);
        }
    }
    // Put the bit decoder back at the saved bit offset, waiting for the IPU between commands
    while (*(volatile s32*)0x10002010 < 0) {
        ;
    }
    *(volatile u32*)0x10002000 = bitOffset;
    while (*(volatile s32*)0x10002010 < 0) {
        ;
    }
    // Restart the input channel, if it had anything left
    if (inAddress == 0) {
        return;
    }
    if (inCount == 0) {
        return;
    }
    *(volatile u32*)0x1000B410 = inAddress;
    *(volatile u32*)0x1000B430 = state->inTagAddress;
    *(volatile u32*)0x1000B420 = inCount;
    StartIpuInputTransfer(state->inControl | 0x100);
}

// Waits while the IPU is busy (mode 0) or tells whether it is (mode 1).
u32 SyncIpu(s32 mode, s32 unused)
{
    u32 result = 0;
    switch (mode) {
    case 0:
        while (*(volatile s32*)0x10002010 < 0) {
        }
        result = 0;
        break;
    case 1:
        result = *(volatile u32*)0x10002010 >> 31;
        break;
    }
    return result;
}
