// SPDX-License-Identifier: CC0-1.0
// One transfer of a DMA chain to the IOP's memory, as the kernel library's StartIopDma (and
// StartIopDmaFromInterrupt) takes an array of them: the data's EE address, its IOP address, its
// size in bytes and the transfer's mode word. The command channel sends its packets this way
// (SendCommandPacket, src/sdk/command_channel.cpp), the IOP reset its reset packet (SendIopReset,
// iop_reset.cpp), the pad library a slot's DMA words (SendPadDma, pad.c) and the movie player its
// audio blocks (WriteIopRingBlock, src/game/movie_player.cpp). C and C++. Written for this
// project from the game's code.
#ifndef IOP_DMA_TRANSFER_H
#define IOP_DMA_TRANSFER_H

#include "common.h"

typedef struct IopDmaTransfer {
    s32 src;        // 0x00: the EE address
    s32 dst;        // 0x04: the IOP address
    s32 size;       // 0x08: in bytes
    s32 mode;       // 0x0C: 0, or 0x44 for a command packet
} IopDmaTransfer;

#endif
