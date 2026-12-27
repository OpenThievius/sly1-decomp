/* SPDX-License-Identifier: CC0-1.0 */
/* The DMA library: the reset and the settings of the EE's DMA controller, and the start of a
 * channel's transfer and the wait for its end. */
#include "common.h"
#include "ee_registers.h"
#include "dma_channel.h"

#define DMA_CTRL_ENABLE 0x1           /* D_CTRL's DMAE: the controller runs */
#define DMA_STAT_STATUS_BITS 0xFF1F   /* D_STAT's interrupt status bits (write 1 to clear) */
#define DMA_STAT_MASK_BITS 0xFF1F0000 /* D_STAT's interrupt mask bits (write 1 to toggle) */
#define DMA_SYNC_TIMEOUT 0x1000000    /* polls before a wait gives up */

/* D_CTRL's fields: the release of the bus between slices, the channel that drains the memory FIFO,
 * the source and the drain of the stall control, and the cycles of a release. */
#define DMA_CTRL_RELE 0x2
#define DMA_CTRL_MFD_SHIFT 2
#define DMA_CTRL_MFD_MASK 0xC
#define DMA_CTRL_STS_SHIFT 4
#define DMA_CTRL_STS_MASK 0x30
#define DMA_CTRL_STD_SHIFT 6
#define DMA_CTRL_STD_MASK 0xC0
#define DMA_CTRL_RCYC_SHIFT 8
#define DMA_CTRL_RCYC_MASK 0x300      /* Bug: the field has a third bit, 0x400, which stays set */
#define DMA_RELEASE_CYCLE_COUNT 6
#define DMA_PCR_CDE_SHIFT 16          /* D_PCR's channel enables, in its high half */
#define DMA_SQWC_TQWC_SHIFT 16        /* D_SQWC's transfer count, in its high half */

/* The controller's settings. */
typedef struct DmaSettings {
    u8 stallSource;         /* the channel whose progress the stall control follows */
    u8 stallDrain;          /* the channel it holds back */
    u8 fifoDrain;           /* the channel that empties the memory FIFO */
    u8 releaseCycle;        /* 0: the bus is not released; else D_CTRL's RCYC plus 1 */
    u16 channelEnables;     /* D_PCR's high half: the channels the priority control lets run */
    u16 copControl;         /* D_PCR's low half: the channels that drive COP0's condition */
    u16 skipCount;          /* D_SQWC: quadwords skipped, and transferred, by an interleaved transfer */
    u16 transferCount;
    void* ring;             /* the memory FIFO's buffer, and its size */
    u32 ringSize;
} DmaSettings;

#include "functions/text_format.h"
#include "functions/dma.h"

DmaChannel* g_dmaChannels[DMA_CHANNEL_COUNT] = {
    (DmaChannel*)DMA_VIF0_CHCR, (DmaChannel*)DMA_VIF1_CHCR, (DmaChannel*)DMA_GIF_CHCR, (DmaChannel*)DMA_FROM_IPU_CHCR,
    (DmaChannel*)DMA_TO_IPU_CHCR, (DmaChannel*)DMA_FROM_SIF0_CHCR, (DmaChannel*)DMA_TO_SIF1_CHCR, (DmaChannel*)DMA_SIF2_CHCR,
    (DmaChannel*)DMA_FROM_SPR_CHCR, (DmaChannel*)DMA_TO_SPR_CHCR,
};
/* The library's name and version. */
char g_dmaLibraryVersion[16] __attribute__((aligned(16))) = "PsIIlibdma  2400";
/* All but the IOP's channels, which the kernel runs. */
s32 g_dmaChannelsToReset[DMA_CHANNEL_COUNT] = { 1, 1, 1, 1, 1, 0, 0, 0, 1, 1 };
/* D_CTRL's STS, STD and MFD for each channel, 0 for one that cannot have the role. */
u8 g_dmaStallSourceCodes[] = { 0, 0, 0, 3, 0, 1, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0 };
u8 g_dmaStallDrainCodes[] = { 0, 1, 2, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
u8 g_dmaFifoDrainCodes[] = { 0, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
DmaSettings g_dmaSettings = { 0 };

/* Sets count bytes to 0. */
void ClearBytes(u8* dst, s32 count)
{
    s32 i;

    for (i = count - 1; i != -1; i--) {
        *dst++ = 0;
    }
}

/* The registers of a channel (DMA_CHANNEL_), or NULL for a number that is none. */
DmaChannel* GetDmaChannel(u32 channel)
{
    if (channel < DMA_CHANNEL_COUNT) {
        return g_dmaChannels[channel];
    }
    return NULL;
}

/* Resets the controller and the channels of g_dmaChannelsToReset, with no settings, and enables it
 * when the mode is DMA_RESET_ENABLE. Returns whether it was enabled before. */
s32 ResetDmaController(s32 mode)
{
    DmaSettings settings;
    s32 wasEnabled = EE_REGISTER(DMA_CTRL) & DMA_CTRL_ENABLE;
    s32 i;

    for (i = 0; i < DMA_CHANNEL_COUNT; i++) {
        if (g_dmaChannelsToReset[i] != 0) {
            DmaChannel* channel = g_dmaChannels[i];
            channel->chcr.word = 0;
            channel->tadr = 0;
            channel->madr = 0;
            channel->asr1 = 0;
            channel->asr0 = 0;
            channel->sadr = 0;
        }
    }
    /* Clear the interrupts' status bits, and their masks: writing a set mask bit back toggles it. */
    EE_REGISTER(DMA_STAT) = DMA_STAT_STATUS_BITS;
    EE_REGISTER(DMA_STAT) = EE_REGISTER(DMA_STAT) & DMA_STAT_MASK_BITS;
    ClearBytes((u8*)&settings, sizeof(settings));
    SetDmaSettings(&settings);
    if (mode == DMA_RESET_ENABLE) {
        EE_REGISTER(DMA_CTRL) |= DMA_CTRL_ENABLE;
    }
    return wasEnabled;
}

/* Sets the controller's settings and keeps a copy. Returns 0, or -1 to -4 for the first of the four
 * D_CTRL fields that is out of range; the settings then stay as they were. */
s32 SetDmaSettings(DmaSettings* settings)
{
    u32 ctrl = EE_REGISTER(DMA_CTRL);
    u32 pcr = EE_REGISTER(DMA_PCR);
    u32 sqwc = EE_REGISTER(DMA_SQWC);
    u32 rbor = EE_REGISTER(DMA_RBOR);
    u32 rbsr = EE_REGISTER(DMA_RBSR);

    if (settings->stallSource >= DMA_CHANNEL_COUNT) {
        return -1;
    }
    if (settings->stallDrain >= DMA_CHANNEL_COUNT) {
        return -2;
    }
    if (settings->fifoDrain >= DMA_CHANNEL_COUNT) {
        return -3;
    }
    if (settings->releaseCycle > DMA_RELEASE_CYCLE_COUNT) {
        return -4;
    }
    ctrl = (ctrl & ~DMA_CTRL_STS_MASK) | (g_dmaStallSourceCodes[settings->stallSource] << DMA_CTRL_STS_SHIFT);
    ctrl = (ctrl & ~DMA_CTRL_STD_MASK) | (g_dmaStallDrainCodes[settings->stallDrain] << DMA_CTRL_STD_SHIFT);
    ctrl = (ctrl & ~DMA_CTRL_MFD_MASK) | (g_dmaFifoDrainCodes[settings->fifoDrain] << DMA_CTRL_MFD_SHIFT);
    if (settings->releaseCycle != 0) {
        ctrl |= DMA_CTRL_RELE;
        ctrl = (ctrl & ~DMA_CTRL_RCYC_MASK) | ((settings->releaseCycle - 1) << DMA_CTRL_RCYC_SHIFT);
    } else {
        ctrl &= ~DMA_CTRL_RELE;
    }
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

/* Stops a channel whose transfer does not end. */
static inline void StopChannel(DmaChannel* channel)
{
    PrintFormatted("libdma: sync timeout\n");
    while (channel->chcr.control.running) {
        channel->chcr.control.running = 0;
    }
}

/* Waits for a channel's transfer to end, and stops it after DMA_SYNC_TIMEOUT polls. */
static inline void WaitWhileRunning(DmaChannel* channel)
{
    s32 timeout = DMA_SYNC_TIMEOUT;

    while (channel->chcr.word & DMA_CHCR_STR) {
        if (--timeout < 0) {
            StopChannel(channel);
        }
    }
}

/* Sends a chain to a channel's device, once its last transfer has ended. A tag address register
 * that reads all ones stays as it is. */
void StartDmaChain(DmaChannel* channel, void* tagAddress)
{
    WaitWhileRunning(channel);
    if (channel->tadr != 0xFFFFFFFF) {
        channel->tadr = (u32)tagAddress;
    }
    channel->qwc = 0;
    channel->chcr.word = (channel->chcr.word & ~DMA_CHCR_MODE_MASK) | DMA_CHCR_STR | DMA_CHCR_CHAIN | DMA_CHCR_FROM_MEMORY;
}

/* Receives a chain from a channel's device, whose tags say where the data goes, once its last
 * transfer has ended. */
void StartDmaChainToMemory(DmaChannel* channel)
{
    WaitWhileRunning(channel);
    channel->qwc = 0;
    channel->chcr.word = ((((channel->chcr.word & ~DMA_CHCR_MODE_MASK) | DMA_CHCR_CHAIN) & ~DMA_CHCR_FROM_MEMORY) | DMA_CHCR_STR);
}

/* DMA_WAIT_BLOCK: waits for a channel's transfer to end, at most timeout polls (0 for the library's
 * own limit), and returns 0. DMA_WAIT_POLL: returns whether it is still running. */
s32 WaitDmaChannel(DmaChannel* channel, s32 mode, s32 timeout)
{
    if (mode == DMA_WAIT_POLL) {
        return channel->chcr.control.running;
    }
    if (timeout == 0) {
        timeout = DMA_SYNC_TIMEOUT;
    }
    while (channel->chcr.word & DMA_CHCR_STR) {
        if (--timeout < 0) {
            StopChannel(channel);
        }
    }
    return 0;
}
