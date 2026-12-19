/* SPDX-License-Identifier: CC0-1.0 */
/* The graphics-library routine of src/sdk/graph.c that needs inline assembly: the clear packet
 * (FillClearSpritePacket). The registers and their bits are those of the public GS
 * documentation. */
#include "common.h"
#include "gs_registers.h"
#include "functions/graph.h"

/* sync: every earlier load and store completes before any later one. Volatile with a memory
 * clobber, so the compiler keeps it after the packet's stores. */
static __inline__ void SyncMemory(void)
{
    __asm__ volatile("sync" : : : "memory");
}

/* The count of A+D register writes in a clear packet. */
#define CLEAR_PACKET_REGISTERS 6
/* RGBAQ's Q, 1.0f, in its high word. */
#define RGBAQ_Q_ONE ((u64)0x3F800000 << 32)
/* XYZ2: x and y in 12.4 fixed point at bits 0 and 16, z at bit 32. It shifts the
 * sign-extended 12.4 values, so a negative coordinate (no caller passes one) sets every bit above
 * its field; the cast to s64 keeps that. */
#define CLEAR_XYZ(x, y, z) ((u64)(s64)(s32)((x) << 4) | (u64)(s64)(s32)((y) << 4) << 16 | (u64)(z) << 32)

/* Writes into packet the A+D words of a clear: the depth test turned to "always", a sprite from
 * (x, y) to (x + w, y + h) at depth `depth` in the color red, green, blue, alpha (their low
 * bytes; the coordinates, sizes and ztest are taken as 16-bit values), and the depth test set
 * back to method ztest & 3 (or to "always" when ztest is 0). Returns the count of register
 * writes, 6. The closing sync makes the stores complete before the packet is sent by DMA. */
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
