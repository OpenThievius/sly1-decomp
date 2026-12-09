/* SPDX-License-Identifier: CC0-1.0 */
/* The clean build's C library memory fill (FillMemory, memset), in place of the toolchain's
 * hand-written assembly kept by src/lib/memory_set.cpp. Written for this project. */
#include "common.h"

/* A quadword, stored by one 128-bit store (sq). */
typedef unsigned int u128 __attribute__((mode(TI)));

/* The fill byte in all lanes of a quadword: written as two doublewords, read as one quadword. */
typedef union FillPattern {
    u64 dword[2];
    u128 qword;
} FillPattern;

/* Sets n bytes at dst to value's low byte and returns dst; n is an unsigned count.
 *
 * When n is at least 8 and dst is 16-byte aligned, it stores 32 bytes at a time as two
 * quadwords while at least 32 remain, then 8 at a time as doublewords, then the rest byte by
 * byte; otherwise byte by byte. This is retail's order of stores. */
void* FillMemory(void* dst, s32 value, u32 n)
{
    u8* d = (u8*)dst;
    u8 byte = (u8)value;

    if (n >= 8 && ((uptr)d & 15) == 0) {
        FillPattern pattern;
        u64 dword = byte;

        /* By shifts: the EE has no 64-bit multiply, and the PS2 compiler's long long is 128 bits */
        dword |= dword << 8;
        dword |= dword << 16;
        dword |= dword << 32;

        pattern.dword[0] = dword;
        pattern.dword[1] = dword;
        while (n >= 32) {
            ((u128*)d)[0] = pattern.qword;
            ((u128*)d)[1] = pattern.qword;
            d += 32;
            n -= 32;
        }
        while (n >= 8) {
            *(u64*)d = dword;
            d += 8;
            n -= 8;
        }
    }
    for (; n != 0; n--) {
        *d++ = byte;
    }
    return dst;
}
