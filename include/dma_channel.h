// SPDX-License-Identifier: CC0-1.0
// A DMA channel's register block, as GetDmaChannel gives it and the game's code
// sets it: the scratchpad transfers (StartToSprChain and StartFromSprChain, object_properties.cpp)
// write the control register and the scratchpad address. InitDmaChannels
// takes the channels and packet_writer.cpp defines the pointers. The DMA library (src/sdk/dma.c)
// describes the whole block itself, with the control register volatile, as its waits need it.
// Written for this project from what the game's code does.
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
