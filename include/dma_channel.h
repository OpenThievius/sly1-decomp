// SPDX-License-Identifier: CC0-1.0
// A DMA channel's register block, as GetDmaChannel (func_002027A0) gives it and the game's code
// sets it: the scratchpad transfers (func_001C2430 and func_001C25B0, object_properties.cpp)
// write the control register and the scratchpad address. InitDmaChannels (func_00152810)
// takes the channels and pooled_object.cpp defines the pointers. Written for this project from
// what retail's code does.
#ifndef DMA_CHANNEL_H
#define DMA_CHANNEL_H

#include "common.h"

struct DmaChannel {
    s32 chcr;               // 0x00: its control register (bit 6 cleared or set)
    u8 pad04[0x80 - 0x04];
    s32 sadr;               // 0x80: the scratchpad address
};

extern DmaChannel* g_fromSprChannel;    // channel 8, from the scratchpad
extern DmaChannel* g_toSprChannel;      // channel 9, to the scratchpad

#endif
