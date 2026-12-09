/* SPDX-License-Identifier: CC0-1.0 */
/* The clean build's C library memory copy (CopyBytes), in place of the toolchain's hand-written
 * assembly kept by src/lib/memory_copy.cpp. Written for this project. */
#include "common.h"

/* A quadword, moved by one 128-bit load and store (lq, sq). */
typedef unsigned int u128 __attribute__((mode(TI)));

/* Copies n bytes from src to dst, front to back, and returns dst; n is an unsigned count.
 *
 * When n is at least 32 and both addresses are 16-byte aligned, it copies 32 bytes at a time as
 * two quadwords, then 8 at a time as doublewords, then the rest byte by byte; otherwise byte by
 * byte. This is retail's order of moves. Every block is loaded before it is stored, and when
 * the blocks are used the two addresses differ by a multiple of 16, so the ranges either are the
 * same or are at least a block apart: even overlapping ranges end as a front-to-back copy byte
 * by byte would leave them, as retail's do. */
void* CopyBytes(void* dst, const void* src, u32 n)
{
    u8* d = (u8*)dst;
    const u8* s = (const u8*)src;

    if (n >= 32 && (((uptr)d | (uptr)s) & 15) == 0) {
        do {
            ((u128*)d)[0] = ((const u128*)s)[0];
            ((u128*)d)[1] = ((const u128*)s)[1];
            d += 32;
            s += 32;
            n -= 32;
        } while (n >= 32);
        while (n >= 8) {
            *(u64*)d = *(const u64*)s;
            d += 8;
            s += 8;
            n -= 8;
        }
    }
    for (; n != 0; n--) {
        *d++ = *s++;
    }
    return dst;
}
