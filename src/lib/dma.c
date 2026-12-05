/* SPDX-License-Identifier: CC0-1.0 */
/* The DMA library, one object in retail from 0x202768 to 0x202D08: the table of the EE's ten
 * DMA channels, the reset of the controller and its settings, the start of a channel's transfer
 * and the wait for its end. Its .data holds the table of channels, the library's identification
 * string, which channels the reset clears, the controller's priority codes and the last
 * settings; its .rodata the one message of its three waits. The linker stripped three of its
 * functions and left remnants of them. C, built by the cc1 of 2.9-ee-991111 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "asm_func.h"

/* A channel's register block: CHCR, MADR, QWC, TADR and the address registers after them,
 * every 0x10 bytes; CHCR's bit 8 (STR) is set while the channel transfers. */
typedef struct DmaChannel {
    volatile s32 chcr;
    u8 pad04[0x0C];
    s32 madr;
    u8 pad14[0x0C];
    s32 qwc;
    u8 pad24[0x0C];
    u32 tadr;
    u8 pad34[0x0C];
    s32 asr0;
    u8 pad44[0x0C];
    s32 asr1;
    u8 pad54[0x2C];
    s32 sadr;
} DmaChannel;

/* The controller's settings, as the reset gives them and the last set keeps them. */
typedef struct DmaSettings {
    u8 release;
    u8 mfifo;
    u8 stall;
    u8 stall_drain;
    u16 channelEnables;   /* D_PCR's high half: the channels priority control enables */
    u16 copControl;       /* D_PCR's low half: the channels that drive COP0's condition */
    u16 skipCount;        /* D_SQWC's skip count */
    u16 transferCount;    /* D_SQWC's transfer count */
    void* ring;           /* D_RBOR: the ring buffer's address */
    u32 ringSize;         /* D_RBSR: the ring buffer's size */
} DmaSettings;

s32 PrintFormatted(const char* fmt, ...);
s32 SetDmaSettings(DmaSettings* settings);

DmaChannel* g_dmaChannels[10] = {
    (DmaChannel*)0x10008000, (DmaChannel*)0x10009000, (DmaChannel*)0x1000A000, (DmaChannel*)0x1000B000,
    (DmaChannel*)0x1000B400, (DmaChannel*)0x1000C000, (DmaChannel*)0x1000C400, (DmaChannel*)0x1000C800,
    (DmaChannel*)0x1000D000, (DmaChannel*)0x1000D400,
};
/* On 16 bytes, as retail has it after the table's 8 bytes of padding. */
char g_dmaLibraryVersion[16] __attribute__((aligned(16))) = "PsIIlibdma  2400";
s32 g_dmaChannelsToReset[10] = { 1, 1, 1, 1, 1, 0, 0, 0, 1, 1 };
u8 g_dmaReleaseBits[16] = { 0, 0, 0, 3, 0, 1, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0 };
u8 g_dmaMfifoBits[16] = { 0, 1, 2, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
u8 g_dmaStallBits[16] = { 0, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
DmaSettings g_dmaSettings = { 0 };
u32 D_002793F0[4] = { 0 };

/* Sets n bytes at dst to 0 (a byte loop, not memset); ResetDmaController clears its settings record
 * with it. */
void ClearBytes(u8* dst, s32 n)
{
    s32 i = n - 1;
    if (n != 0) {
        do {
            *dst = 0;
            i--;
            dst++;
        } while (i != -1);
    }
}

/* The register block of DMA channel index (0 to 9, from the table g_dmaChannels, the blocks at
 * 0x10008000 to 0x1000D400), or 0 for a larger index. */
DmaChannel* GetDmaChannel(u32 index)
{
    if (index < 10)
        return g_dmaChannels[index];
    return 0;
}

/* Resets the DMA controller: zeroes the registers of each channel marked in g_dmaChannelsToReset
 * (channels 0 to 4, 8 and 9), clears the controller's pending interrupt bits at 0x1000E010, sets
 * its settings to zero with SetDmaSettings and, when mode is 1, enables it (bit 0 of 0x1000E000).
 * Returns whether it was enabled before. InitDmaChannels calls it. */
s32 ResetDmaController(s32 mode)
{
    DmaSettings settings;
    s32 wasEnabled = *(volatile u32*)0x1000E000 & 1;
    s32 i;
    u32 pending;

    /* Clear the registers of the channels this library owns */
    for (i = 0; i < 10; i++) {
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
    *(volatile u32*)0x1000E010 = 0xFF1F;
    pending = *(volatile u32*)0x1000E010 & 0xFF1F0000;
    *(u32*)0x1000E010 = pending;
    ClearBytes((u8*)&settings, 0x14);
    SetDmaSettings(&settings);
    if (mode == 1) {
        volatile u32* ctrl = (volatile u32*)0x1000E000;
        *ctrl |= 1;
    }
    return wasEnabled;
}

/* Writes the controller's settings (the control word at 0x1000E000 with the release, memory-FIFO,
 * stall-source and stall-drain fields mapped through the g_dma*Bits tables, then the registers at
 * 0x1000E020 to 0x1000E050) and keeps a copy in g_dmaSettings. Returns 0, or -1 to -4 for the
 * first field out of range (nothing is written). */
s32 SetDmaSettings(DmaSettings* settings)
{
    u32 ctrl = *(volatile u32*)0x1000E000;
    u32 pcr = *(volatile u32*)0x1000E020;
    u32 sqwc = *(volatile u32*)0x1000E030;
    u32 rbor = *(volatile u32*)0x1000E050;
    u32 rbsr = *(volatile u32*)0x1000E040;
    /* Check every field before writing any register */
    if (settings->release >= 10) return -1;
    if (settings->mfifo >= 10) return -2;
    if (settings->stall >= 10) return -3;
    if (settings->stall_drain >= 7) return -4;
    /* D_CTRL's release cycle, memory FIFO drain channel, stall source and stall drain channel */
    ctrl = (ctrl & ~0x30u) | (g_dmaReleaseBits[settings->release] << 4);
    ctrl = (ctrl & ~0xC0u) | (g_dmaMfifoBits[settings->mfifo] << 6);
    ctrl = (ctrl & ~0xCu) | (g_dmaStallBits[settings->stall] << 2);
    if (settings->stall_drain) {
        ctrl |= 2;
        ctrl = (ctrl & ~0x300u) | ((settings->stall_drain - 1) << 8);
    } else {
        ctrl &= ~2u;
    }
    /* D_PCR, D_SQWC and the ring buffer's size and address */
    pcr = (settings->channelEnables << 16) | settings->copControl;
    sqwc = (settings->transferCount << 16) | settings->skipCount;
    rbsr = settings->ringSize;
    *(volatile u32*)0x1000E000 = ctrl;
    *(volatile u32*)0x1000E020 = pcr;
    rbor = (u32)settings->ring;
    *(volatile u32*)0x1000E030 = sqwc;
    *(volatile u32*)0x1000E050 = rbor;
    *(volatile u32*)0x1000E040 = rbsr;
    g_dmaSettings = *settings;
    return 0;
}

/* Waits for the channel to be idle (its STR bit clear, with a timeout of 0x1000000 polls after
 * which it prints "libdma: sync timeout" and forces the bit clear), sets its tag address (unless
 * it reads 0xFFFFFFFF), clears the quadword count and starts it in source-chain mode with STR
 * set. SubmitPacketBuffer calls it. */
void StartDmaChain(DmaChannel* ch, void* tadr)
{
    s32 timeout = 0x1000000;
    s32 cur;
    s32 next;

    while (ch->chcr & 0x100) {
        if (--timeout < 0) {
            PrintFormatted("libdma: sync timeout\n");
            cur = ch->chcr;
            if (((u32)cur >> 8) & 1) {
                while (((u32)cur >> 8) & 1) {
                    next = cur & ~0x100;
                    cur = next;
                }
                ch->chcr = next;
            }
        }
    }
    if (ch->tadr != 0xFFFFFFFF) {
        ch->tadr = (u32)tadr;
    }
    ch->qwc = 0;
    ch->chcr = (ch->chcr & ~0xC) | 0x105;
}

LINKER_REMNANT(func_00202B58);

/* Waits for the channel as StartDmaChain does, then starts it in chain mode towards memory (the
 * direction bit cleared, mode bits 0x4) with no tag address set; StartFromSprChain calls it. */
void StartDmaChainToMemory(DmaChannel* ch)
{
    s32 timeout = 0x1000000;
    s32 cur;
    s32 next;

    while (ch->chcr & 0x100) {
        if (--timeout < 0) {
            PrintFormatted("libdma: sync timeout\n");
            cur = ch->chcr;
            if (((u32)cur >> 8) & 1) {
                while (((u32)cur >> 8) & 1) {
                    next = cur & ~0x100;
                    cur = next;
                }
                ch->chcr = next;
            }
        }
    }
    ch->qwc = 0;
    ch->chcr = ((((ch->chcr & ~0xC) | 0x4) & ~0x1) | 0x100);
}

LINKER_REMNANT(func_00202C30);

/* Waits for the channel's transfer to end (mode 0, with timeout polls, 0x1000000 when 0, after
 * which it prints "libdma: sync timeout" and forces the STR bit clear; returns 0), or in mode 1
 * just returns whether it is still running (1) or not (0). RunRenderThread calls it. */
s32 WaitDmaChannel(DmaChannel* ch, s32 mode, s32 timeout)
{
    s32 cur;
    s32 next;

    if (mode == 1) {
        return ((u32)ch->chcr >> 8) & 1;
    }
    if (timeout == 0) {
        timeout = 0x1000000;
    }
    while (ch->chcr & 0x100) {
        if (--timeout < 0) {
            PrintFormatted("libdma: sync timeout\n");
            cur = ch->chcr;
            if (((u32)cur >> 8) & 1) {
                while (((u32)cur >> 8) & 1) {
                    next = cur & ~0x100;
                    cur = next;
                }
                ch->chcr = next;
            }
        }
    }
    return 0;
}

LINKER_REMNANT(func_00202D00);
