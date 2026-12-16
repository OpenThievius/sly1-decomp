// SPDX-License-Identifier: CC0-1.0
// The modes the DMA library's reset and wait take (src/sdk/dma.c). Apart from dma_channel.h,
// whose register block the library describes itself, with its control register volatile.
// Written for this project from what the game's code does.
#ifndef DMA_MODE_H
#define DMA_MODE_H

// WaitDmaChannel's mode.
enum DmaWaitMode {
    DMA_WAIT_BLOCK = 0,     // wait until the transfer ends
    DMA_WAIT_POLL = 1,      // only answer whether the channel still transfers
};

// ResetDmaController's mode.
enum DmaResetMode {
    DMA_RESET_KEEP_DISABLED = 0,    // the controller is left as the reset leaves it
    DMA_RESET_ENABLE = 1,           // the controller is enabled after the reset (D_CTRL's DMAE)
};

#endif
