/* SPDX-License-Identifier: CC0-1.0 */
/* The build's graphics-library routines that src/sdk/graph.c keeps as original assembly:
 * the reset of the paths to the GS (ResetGsPaths) and the wait for them to go idle
 * (WaitGsPaths), which need the VU control registers, and the clear packet (FillClearSpritePacket).
 * Written for this project from what retail's routines do; the registers and their bits are
 * those of the public EE and GS documentation. */
#include "common.h"
#include "ee_registers.h"
#include "gs_registers.h"

/* A quadword, written to a FIFO by one 128-bit store (sq). */
typedef unsigned int u128 __attribute__((mode(TI)));

/* The EE registers of the paths to the GS that ee_registers.h does not name. */
#define VIF1_STAT 0x10003C00        /* VIF1's status: bits 0-1 (VPS) are 0 while it is idle */
#define VIF1_ERR 0x10003C20         /* VIF1's error mask */
#define VIF1_FIFO 0x10005000        /* VIF1's input FIFO: a 128-bit write queues a quadword */
#define GIF_CTRL 0x10003000         /* the GIF's control register */
#define GIF_STAT 0x10003020         /* the GIF's status: bits 10-11 (APATH), the active path */
#define DMA_VIF1_CHCR 0x10009000    /* channel 1, into VIF1 */

#define VIF_FBRST_RST 0x1           /* resets the VIF */
#define VIF_ERR_ME0 0x2             /* masks the DMAtag mismatch error */
#define VIF_STAT_VPS 0x3
#define GIF_CTRL_RST 0x1            /* resets the GIF */
#define GIF_STAT_APATH 0xC00

/* The VU control registers, COP2 control registers 28 (FBRST) and 29 (VPU-STAT), and their
 * bits. */
#define VU_FBRST_RS1 0x200          /* resets VU1 */
#define VU_FBRST_DE0 0x4            /* VU0's D bit enabled */
#define VU_FBRST_DE1 0x400          /* VU1's D bit enabled */
#define VPU_STAT_VBS1 0x100         /* VU1 is running a microprogram */

/* The words the path reset sends to VIF1, each group one quadword (src/sdk/graph.c defines them). */
extern u32 g_vif1ResetCodes[4];
extern u32 g_vif1ResetPathCodes[4];

/* Inline assembly for what C cannot express: the COP2 control-register moves (cfc2/ctc2) and
 * the two synchronizing instructions. The .ni forms neither wait for nor stall on a VU0
 * microprogram, as retail's. Each is volatile with a memory clobber, so the compiler keeps it in
 * order with the hardware-register accesses around it.
 *
 * Retail puts a nop after each cfc2 (three in its first poll loop) and after its last ctc2.
 * None is written here: a cfc2's result may be used by the next instruction, as retail's own
 * compiled code does (`cfc2.ni $v0, $vi17` then `xori $v0, $v0, 0xF0`, at 0x125D74 and twelve
 * more sites), and the VIF1 codes sent after the last ctc2 start no VU1 program, so the D
 * bits it enables need not be in place for them. (The assembler adds nops of its own before the
 * poll loop's branch; they change nothing either.) */
static __inline__ u32 ReadVuFbrst(void)
{
    u32 value;
    __asm__ volatile("cfc2.ni %0, $vi28" : "=r"(value) : : "memory");
    return value;
}

static __inline__ void WriteVuFbrst(u32 value)
{
    __asm__ volatile("ctc2.ni %0, $vi28" : : "r"(value) : "memory");
}

static __inline__ u32 ReadVpuStat(void)
{
    u32 value;
    __asm__ volatile("cfc2.ni %0, $vi29" : "=r"(value) : : "memory");
    return value;
}

/* sync: every earlier load and store completes before any later one. */
static __inline__ void SyncMemory(void)
{
    __asm__ volatile("sync" : : : "memory");
}

/* sync.p: the instructions before it complete before any after it issues. */
static __inline__ void SyncPipeline(void)
{
    __asm__ volatile("sync.p" : : : "memory");
}

/* Resets the paths that carry data to the GS: resets VIF1 (masking its DMAtag mismatch error),
 * resets VU1 and waits for it to stop, enables both VUs' D bits, sends VIF1 its codes that clear
 * its cycle, mask, mode and PATH3 mask and its double-buffer registers, and resets the GIF.
 *
 * The sync makes VIF1's register writes complete before VU1 is reset through COP2, a different
 * route; the sync.p makes the reset take effect before VU1's status is polled. Both are retail's. */
void ResetGsPaths(void)
{
    EE_REGISTER(VIF1_FBRST) = VIF_FBRST_RST;
    EE_REGISTER(VIF1_ERR) = VIF_ERR_ME0;
    SyncMemory();
    WriteVuFbrst(ReadVuFbrst() | VU_FBRST_RS1);
    SyncPipeline();
    while (ReadVpuStat() & VPU_STAT_VBS1) {
    }
    WriteVuFbrst(VU_FBRST_DE0 | VU_FBRST_DE1);
    *(volatile u128*)VIF1_FIFO = *(u128*)g_vif1ResetCodes;
    *(volatile u128*)VIF1_FIFO = *(u128*)g_vif1ResetPathCodes;
    EE_REGISTER(GIF_CTRL) = GIF_CTRL_RST;
}

/* The paths WaitGsPaths waits on, one bit each. */
#define PATH_BUSY_DMA_VIF1 0x1
#define PATH_BUSY_DMA_GIF 0x2
#define PATH_BUSY_VIF1 0x4
#define PATH_BUSY_VU1 0x8
#define PATH_BUSY_GIF 0x10

/* Waits until everything bound for the GS is through: DMA channels 1 and 2 stopped, VIF1 idle,
 * VU1 stopped and no GIF path active. Each pass reads all five statuses, in retail's order.
 * Returns 0; it takes no arguments (callers that pass some are not read). */
s32 WaitGsPaths(void)
{
    u32 busy;

    do {
        busy = 0;
        if (EE_REGISTER(DMA_VIF1_CHCR) & DMA_CHCR_STR) {
            busy |= PATH_BUSY_DMA_VIF1;
        }
        if (EE_REGISTER(DMA_GIF_CHCR) & DMA_CHCR_STR) {
            busy |= PATH_BUSY_DMA_GIF;
        }
        if (EE_REGISTER(VIF1_STAT) & VIF_STAT_VPS) {
            busy |= PATH_BUSY_VIF1;
        }
        if (ReadVpuStat() & VPU_STAT_VBS1) {
            busy |= PATH_BUSY_VU1;
        }
        if (EE_REGISTER(GIF_STAT) & GIF_STAT_APATH) {
            busy |= PATH_BUSY_GIF;
        }
    } while (busy != 0);
    return 0;
}

/* The count of A+D register writes in a clear packet. */
#define CLEAR_PACKET_REGISTERS 6
/* RGBAQ's Q, 1.0f, in its high word. */
#define RGBAQ_Q_ONE ((u64)0x3F800000 << 32)
/* XYZ2: x and y in 12.4 fixed point at bits 0 and 16, z at bit 32. Retail shifts the
 * sign-extended 12.4 values, so a negative coordinate (no caller passes one) sets every bit above
 * its field; the cast to s64 keeps that. */
#define CLEAR_XYZ(x, y, z) ((u64)(s64)(s32)((x) << 4) | (u64)(s64)(s32)((y) << 4) << 16 | (u64)(z) << 32)

/* Writes into packet the A+D words of a clear: the depth test turned to "always", a sprite from
 * (x, y) to (x + w, y + h) at depth `depth` in the color red, green, blue, alpha (their low
 * bytes; the coordinates, sizes and ztest are taken as 16-bit values), and the depth test set
 * back to method ztest & 3 (or to "always" when ztest is 0). Returns the count of register
 * writes, 6. The closing sync makes the stores complete before the packet is sent by DMA, as
 * retail's. */
s32 FillClearSpritePacket(u64* packet, s32 ztest, s32 x, s32 y, s32 w, s32 h, s32 red, s32 green, s32 blue,
                      s32 alpha, s32 depth)
{
    s32 left = (s16)x;
    s32 top = (s16)y;
    s32 right = left + (s16)w;
    s32 bottom = top + (s16)h;
    s16 test = (s16)ztest;

    packet[0] = GS_TEST(0, 0, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS);
    packet[1] = GS_TEST_1;
    packet[11] = GS_TEST_1;
    packet[2] = GS_PRIM_SPRITE;
    packet[3] = GS_PRIM;
    packet[4] = (u64)(u8)red | (u64)(u8)green << 8 | (u64)(u8)blue << 16 | (u64)(u8)alpha << 24 | RGBAQ_Q_ONE;
    packet[5] = GS_RGBAQ;
    packet[6] = CLEAR_XYZ(left, top, (u32)depth);
    packet[7] = GS_XYZ2;
    packet[8] = CLEAR_XYZ(right, bottom, (u32)depth);
    packet[9] = GS_XYZ2;
    if (test != 0) {
        packet[10] = GS_TEST(0, 0, 0, 0, 0, 0, 1, test & 3);
    } else {
        packet[10] = GS_TEST(0, 0, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS);
    }
    SyncMemory();
    return CLEAR_PACKET_REGISTERS;
}
