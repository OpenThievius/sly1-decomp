// SPDX-License-Identifier: CC0-1.0
// The transfers of data into the scratchpad and back: two chains of blocks, one for each half of the
// scratchpad, so that one is loaded while the other's blocks are worked on.
#include "common.h"
#include "spr_transfer.h"
#include "dma_channel.h"
#include "ee_registers.h"
#include "varargs.h"
#include "functions/dma.h"
#include "functions/memory_set.h"
#include "functions/spr_transfer.h"
#include "functions/packet_writer.h"

// Transfer `index`: its tags, written uncached, so that the DMA reads them from memory, and its half of the scratchpad.
static inline SprTransfer MakeSprTransfer(s32 index)
{
    SprTransfer transfer;
    FillMemory(&transfer, 0, sizeof(SprTransfer));
    transfer.tags = (DmaTag*)UNCACHED(index != 0 ? g_sprChainTagsB : g_sprChainTagsA);
    transfer.base = EE_SCRATCHPAD + index * SPR_BUFFER_SIZE;
    return transfer;
}

// The two scratchpad transfers: while the current one's blocks are worked on, the other half is loaded.
SprTransfer g_sprTransfers[] = { MakeSprTransfer(0), MakeSprTransfer(1) };
s32 g_sprTransferIndex = 0;
// The transfers' chain tags.
DmaTag g_sprChainTagsA[SPR_TRANSFER_BLOCK_CAPACITY] __attribute__((aligned(64)));
DmaTag g_sprChainTagsB[SPR_TRANSFER_BLOCK_CAPACITY] __attribute__((aligned(64)));

// Sends the blocks given as (size, address) pairs, ended by a zero size, from main memory into the
// scratchpad half that is not current, one after another, each 16-byte aligned after a quadword for
// its tag. A zero address keeps the block's place and ends what is sent.
void StartToSprChain(s32 size, ...)
{
    SprTransfer* transfer = &g_sprTransfers[1 - g_sprTransferIndex];
    s32 block = 0;
    char* ap = VA_START(size);
    u32 sprAddress = transfer->base;
    // Its last copy out of the scratchpad must be done
    if (transfer->state == SPR_TRANSFER_SENDING_BACK) {
        WaitDmaChannel(g_fromSprChannel, DMA_WAIT_BLOCK, 0);
    }
    transfer->state = SPR_TRANSFER_SENT_IN;
    s32 source = VA_ARG_WORD(ap, s32);
    while (size != 0) {
        s32 nextSize = VA_ARG_WORD(ap, s32);
        size = ALIGN_UP(size, 16);
        sprAddress += sizeof(DmaTag);
        transfer->sizes[block] = size;
        transfer->addrs[block] = sprAddress;
        sprAddress += size;
        s32 nextSource = VA_ARG_WORD(ap, s32);
        if (source != 0) {
            transfer->tags[block].lo = DMA_TAG(nextSource != 0 ? DMA_TAG_REF : DMA_TAG_REFE, size >> 4, source);
        }
        source = nextSource;
        size = nextSize;
        block++;
    }
    transfer->count = block;
    // The tags are sent too
    DmaChannel* channel = g_toSprChannel;
    channel->chcr.control.transferTags = 1;
    channel->sadr = (transfer->base & EE_PHYSICAL_MASK) | DMA_MADR_SPR;
    StartDmaChain(channel, DMA_PHYSICAL_ADDRESS(transfer->tags));
}

// Sends the blocks of the current transfer, as StartToSprChain laid them out, from the scratchpad back
// to the main memory addresses given, ended by null. With fewer addresses than blocks, they are for the last ones.
// A block's tag goes in the quadword before it. The other transfer is free from here on.
void StartFromSprChain(void* firstDst, ...)
{
    void* dsts[SPR_TRANSFER_BLOCK_CAPACITY];
    SprTransfer* transfer = &g_sprTransfers[g_sprTransferIndex];
    s32 block = 0;
    transfer->state = SPR_TRANSFER_SENDING_BACK;
    WaitDmaChannel(g_fromSprChannel, DMA_WAIT_BLOCK, 0);
    char* ap = VA_START(firstDst);
    for (void* dst = firstDst; dst; dst = VA_ARG_WORD(ap, void*)) {
        dsts[block++] = dst;
    }
    // The last block's tag ends the chain.
    s32 i = 0;
    for (block = transfer->count - block; block < transfer->count - 1; block++, i++) {
        ((DmaTag*)transfer->addrs[block])[-1].lo = DMA_TAG(DMA_TAG_CNT, transfer->sizes[block] >> 4, dsts[i]);
    }
    DmaChannel* channel = g_fromSprChannel;
    ((DmaTag*)transfer->addrs[block])[-1].lo = DMA_TAG(DMA_TAG_END, transfer->sizes[block] >> 4, dsts[i]);
    // The tags stay in the scratchpad
    channel->chcr.control.transferTags = 0;
    channel->sadr = (transfer->base & EE_PHYSICAL_MASK) + DMA_MADR_SPR;
    StartDmaChainToMemory(channel);
    transfer = &g_sprTransfers[1 - g_sprTransferIndex];
    if (transfer->state == SPR_TRANSFER_SENDING_BACK) {
        transfer->state = SPR_TRANSFER_DONE;
    }
}
