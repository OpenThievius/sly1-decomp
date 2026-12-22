/* SPDX-License-Identifier: CC0-1.0 */
/* The DMA library: the table of the EE's ten DMA channels, the reset of the controller and its
 * settings, the start of a channel's transfer and the wait for its end. Its data holds the table
 * of channels, the library's identification string, which channels the reset clears, the
 * controller's priority codes and the last settings, and the one message of its three waits. */
#include "common.h"
#include "ee_registers.h"
#include "dma_mode.h"

#define DMA_CTRL_ENABLE 0x1           /* D_CTRL's DMAE: the controller runs */
#define DMA_STAT_STATUS_BITS 0xFF1F   /* D_STAT's interrupt status bits (write 1 to clear) */
#define DMA_STAT_MASK_BITS 0xFF1F0000 /* D_STAT's interrupt mask bits (write 1 to toggle) */
#define DMA_SYNC_TIMEOUT 0x1000000    /* polls before a wait gives up */

/* D_CTRL's fields: cycle stealing, the memory FIFO drain channel, the stall control source and
 * drain channels, and the release cycle (bits 8-10, of which the library clears 8 and 9). */
#define DMA_CTRL_RELE 0x2
#define DMA_CTRL_MFD_SHIFT 2
#define DMA_CTRL_MFD_MASK 0xC
#define DMA_CTRL_STS_SHIFT 4
#define DMA_CTRL_STS_MASK 0x30
#define DMA_CTRL_STD_SHIFT 6
#define DMA_CTRL_STD_MASK 0xC0
#define DMA_CTRL_RCYC_SHIFT 8
#define DMA_CTRL_RCYC_CLEARED 0x300
#define DMA_PCR_CDE_SHIFT 16          /* D_PCR's channel enables, in its high half */
#define DMA_SQWC_TQWC_SHIFT 16        /* D_SQWC's transfer count, in its high half */

/* A channel's register block: CHCR, MADR, QWC, TADR and the address registers after them,
 * every 0x10 bytes; CHCR's bit 8 (STR) is set while the channel transfers. The same block as
 * include/dma_channel.h's DmaChannel, with CHCR volatile: this library's waits poll it while the
 * hardware clears STR. */
typedef struct DmaChannel {
    volatile s32 chcr;
    u8 chcrRest[12];
    s32 madr;
    u8 madrRest[12];
    s32 qwc;
    u8 qwcRest[12];
    u32 tadr;
    u8 tadrRest[12];
    s32 asr0;
    u8 asr0Rest[12];
    s32 asr1;
    u8 asr1Rest[44];
    s32 sadr;
} DmaChannel;

/* The controller's settings, as the reset gives them and the last set keeps them. */
typedef struct DmaSettings {
    u8 release;           /* a channel, mapped by g_dmaStallSourceCodes into D_CTRL's STS (the stall source) */
    u8 mfifo;             /* a channel, mapped by g_dmaStallDrainCodes into D_CTRL's STD (the stall drain) */
    u8 stall;             /* a channel, mapped by g_dmaFifoDrainCodes into D_CTRL's MFD (the memory FIFO drain) */
    u8 stall_drain;       /* 0: no cycle stealing; else D_CTRL's RCYC (the release cycle) plus 1 */
    u16 channelEnables;   /* D_PCR's high half: the channels priority control enables */
    u16 copControl;       /* D_PCR's low half: the channels that drive COP0's condition */
    u16 skipCount;        /* D_SQWC's skip count */
    u16 transferCount;    /* D_SQWC's transfer count */
    void* ring;           /* D_RBOR: the ring buffer's address */
    u32 ringSize;         /* D_RBSR: the ring buffer's size */
} DmaSettings;

#include "functions/text_format.h"
#include "functions/dma.h"

DmaChannel* g_dmaChannels[DMA_CHANNEL_COUNT] = {
    (DmaChannel*)DMA_VIF0_CHCR, (DmaChannel*)DMA_VIF1_CHCR, (DmaChannel*)DMA_GIF_CHCR, (DmaChannel*)DMA_FROM_IPU_CHCR,
    (DmaChannel*)DMA_TO_IPU_CHCR, (DmaChannel*)DMA_FROM_SIF0_CHCR, (DmaChannel*)DMA_TO_SIF1_CHCR, (DmaChannel*)DMA_SIF2_CHCR,
    (DmaChannel*)DMA_FROM_SPR_CHCR, (DmaChannel*)DMA_TO_SPR_CHCR,
};
/* The library's identification string, on 16 bytes. */
char g_dmaLibraryVersion[16] __attribute__((aligned(16))) = "PsIIlibdma  2400";
s32 g_dmaChannelsToReset[DMA_CHANNEL_COUNT] = { 1, 1, 1, 1, 1, 0, 0, 0, 1, 1 };
u8 g_dmaStallSourceCodes[] = { 0, 0, 0, 3, 0, 1, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0 };
u8 g_dmaStallDrainCodes[] = { 0, 1, 2, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
u8 g_dmaFifoDrainCodes[] = { 0, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
DmaSettings g_dmaSettings = { 0 };

/* Sets count bytes at dst to 0 (a byte loop, not memset); ResetDmaController clears its settings
 * record with it. */
void ClearBytes(u8* dst, s32 count)
{
    s32 remaining = count - 1;
    if (count != 0) {
        do {
            *dst = 0;
            remaining--;
            dst++;
        } while (remaining != -1);
    }
}

/* The register block of DMA channel index (0 to 9, from the table g_dmaChannels, the blocks at
 * 0x10008000 to 0x1000D400), or 0 for a larger index. */
DmaChannel* GetDmaChannel(u32 index)
{
    if (index < DMA_CHANNEL_COUNT)
        return g_dmaChannels[index];
    return NULL;
}

/* Resets the DMA controller: zeroes the registers of each channel marked in g_dmaChannelsToReset
 * (channels 0 to 4, 8 and 9), clears the controller's pending interrupt bits in D_STAT, sets
 * its settings to zero with SetDmaSettings and, in mode DMA_RESET_ENABLE, enables it.
 * Returns whether it was enabled before. InitDmaChannels calls it. */
s32 ResetDmaController(s32 mode)
{
    DmaSettings settings;
    s32 wasEnabled = EE_REGISTER(DMA_CTRL) & DMA_CTRL_ENABLE;
    s32 i;

    /* Clear the registers of the channels this library owns */
    for (i = 0; i < DMA_CHANNEL_COUNT; i++) {
        if (g_dmaChannelsToReset[i] != 0) {
            DmaChannel* channel = g_dmaChannels[i];
            channel->chcr = 0;
            channel->tadr = 0;
            channel->madr = 0;
            channel->asr1 = 0;
            channel->asr0 = 0;
            channel->sadr = 0;
        }
    }
    /* Clear the channels' interrupt status bits, then write the set mask bits back to clear them */
    EE_REGISTER(DMA_STAT) = DMA_STAT_STATUS_BITS;
    *(u32*)DMA_STAT = EE_REGISTER(DMA_STAT) & DMA_STAT_MASK_BITS;
    ClearBytes((u8*)&settings, sizeof(settings));
    SetDmaSettings(&settings);
    if (mode == DMA_RESET_ENABLE) {
        EE_REGISTER(DMA_CTRL) |= DMA_CTRL_ENABLE;
    }
    return wasEnabled;
}

/* Writes the controller's settings (D_CTRL with the release, memory-FIFO, stall-source and
 * stall-drain fields mapped through the g_dma*Bits tables, then D_PCR, D_SQWC, D_RBSR and D_RBOR)
 * and keeps a copy in g_dmaSettings. Returns 0, or -1 to -4 for the first field out of range
 * (nothing is written). */
s32 SetDmaSettings(DmaSettings* settings)
{
    u32 ctrl = EE_REGISTER(DMA_CTRL);
    u32 pcr = EE_REGISTER(DMA_PCR);
    u32 sqwc = EE_REGISTER(DMA_SQWC);
    u32 rbor = EE_REGISTER(DMA_RBOR);
    u32 rbsr = EE_REGISTER(DMA_RBSR);
    /* Check every field before writing any register */
    if (settings->release >= DMA_CHANNEL_COUNT) return -1;
    if (settings->mfifo >= DMA_CHANNEL_COUNT) return -2;
    if (settings->stall >= DMA_CHANNEL_COUNT) return -3;
    if (settings->stall_drain >= 7) return -4;
    /* D_CTRL's stall source channel, stall drain channel, memory FIFO drain channel, and cycle
     * stealing with its release cycle */
    ctrl = (ctrl & ~DMA_CTRL_STS_MASK) | (g_dmaStallSourceCodes[settings->release] << DMA_CTRL_STS_SHIFT);
    ctrl = (ctrl & ~DMA_CTRL_STD_MASK) | (g_dmaStallDrainCodes[settings->mfifo] << DMA_CTRL_STD_SHIFT);
    ctrl = (ctrl & ~DMA_CTRL_MFD_MASK) | (g_dmaFifoDrainCodes[settings->stall] << DMA_CTRL_MFD_SHIFT);
    if (settings->stall_drain) {
        ctrl |= DMA_CTRL_RELE;
        ctrl = (ctrl & ~DMA_CTRL_RCYC_CLEARED) | ((settings->stall_drain - 1) << DMA_CTRL_RCYC_SHIFT);
    } else {
        ctrl &= ~DMA_CTRL_RELE;
    }
    /* D_PCR, D_SQWC and the ring buffer's size and address */
    pcr = (settings->channelEnables << DMA_PCR_CDE_SHIFT) | settings->copControl;
    sqwc = (settings->transferCount << DMA_SQWC_TQWC_SHIFT) | settings->skipCount;
    rbsr = settings->ringSize;
    EE_REGISTER(DMA_CTRL) = ctrl;
    EE_REGISTER(DMA_PCR) = pcr;
    rbor = (u32)settings->ring;
    EE_REGISTER(DMA_SQWC) = sqwc;
    EE_REGISTER(DMA_RBOR) = rbor;
    EE_REGISTER(DMA_RBSR) = rbsr;
    g_dmaSettings = *settings;
    return 0;
}

/* Polls until the channel's STR bit is clear; after timeout polls it prints "libdma: sync timeout"
 * and forces the bit clear. The three waits of the library share it. */
static inline void WaitWhileRunning(DmaChannel* channel, s32 timeout)
{
    s32 control;
    s32 stopped;

    while (channel->chcr & DMA_CHCR_STR) {
        if (--timeout < 0) {
            PrintFormatted("libdma: sync timeout\n");
            control = channel->chcr;
            if (((u32)control >> DMA_CHCR_STR_SHIFT) & 1) {
                while (((u32)control >> DMA_CHCR_STR_SHIFT) & 1) {
                    stopped = control & ~DMA_CHCR_STR;
                    control = stopped;
                }
                channel->chcr = stopped;
            }
        }
    }
}

/* Waits for the channel to be idle (WaitWhileRunning), sets its tag address (unless it reads
 * 0xFFFFFFFF), clears the quadword count and starts it in source-chain mode from memory.
 * SubmitPacketBuffer calls it. */
void StartDmaChain(DmaChannel* channel, void* tagAddress)
{
    WaitWhileRunning(channel, DMA_SYNC_TIMEOUT);
    if (channel->tadr != 0xFFFFFFFF) {
        channel->tadr = (u32)tagAddress;
    }
    channel->qwc = 0;
    channel->chcr = (channel->chcr & ~DMA_CHCR_MODE_MASK) | DMA_CHCR_STR | DMA_CHCR_CHAIN | DMA_CHCR_FROM_MEMORY;
}

/* Waits for the channel as StartDmaChain does, then starts it in chain mode towards memory (the
 * direction bit cleared) with no tag address set; StartFromSprChain calls it. */
void StartDmaChainToMemory(DmaChannel* channel)
{
    WaitWhileRunning(channel, DMA_SYNC_TIMEOUT);
    channel->qwc = 0;
    channel->chcr = ((((channel->chcr & ~DMA_CHCR_MODE_MASK) | DMA_CHCR_CHAIN) & ~DMA_CHCR_FROM_MEMORY) | DMA_CHCR_STR);
}

/* Waits for the channel's transfer to end (DMA_WAIT_BLOCK, with timeout polls, DMA_SYNC_TIMEOUT
 * when 0; returns 0), or in DMA_WAIT_POLL just returns whether it is still running (1) or not (0).
 * RunRenderThread calls it. */
s32 WaitDmaChannel(DmaChannel* channel, s32 mode, s32 timeout)
{
    s32 control;
    s32 stopped;

    if (mode == DMA_WAIT_POLL) {
        return ((u32)channel->chcr >> DMA_CHCR_STR_SHIFT) & 1;
    }
    if (timeout == 0) {
        timeout = DMA_SYNC_TIMEOUT;
    }
    /* WaitWhileRunning's loop, with the caller's timeout */
    while (channel->chcr & DMA_CHCR_STR) {
        if (--timeout < 0) {
            PrintFormatted("libdma: sync timeout\n");
            control = channel->chcr;
            if (((u32)control >> DMA_CHCR_STR_SHIFT) & 1) {
                while (((u32)control >> DMA_CHCR_STR_SHIFT) & 1) {
                    stopped = control & ~DMA_CHCR_STR;
                    control = stopped;
                }
                channel->chcr = stopped;
            }
        }
    }
    return 0;
}
