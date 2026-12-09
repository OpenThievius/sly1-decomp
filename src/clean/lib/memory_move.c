/* SPDX-License-Identifier: CC0-1.0 */
/* The clean build's C library overlapping memory copy (MoveMemory), in place of the toolchain's
 * hand-written assembly kept by src/lib/memory_move.cpp. Written for this project. */
#include "common.h"

void* CopyBytes(void* dst, const void* src, u32 n);

/* Copies n bytes from src to dst so that the result is right even when the ranges overlap, and
 * returns dst; n is an unsigned count.
 *
 * When dst lies inside the source range after its start, it copies back to front; otherwise it
 * copies front to back, which is safe there, through CopyBytes (retail's front-to-back half is
 * the same code as CopyBytes, written out again). Retail copies back to front byte by byte; this
 * moves doublewords when both addresses are 8-byte aligned (they are then at least 8 apart, so
 * each doubleword is read before any of its bytes is overwritten), which is faster and leaves
 * the same bytes. */
void* MoveMemory(void* dst, const void* src, u32 n)
{
    u8* d = (u8*)dst;
    const u8* s = (const u8*)src;

    if (!((uptr)s < (uptr)d && (uptr)d < (uptr)s + n)) {
        return CopyBytes(dst, src, n);
    }
    d += n;
    s += n;
    if ((((uptr)dst | (uptr)src) & 7) == 0) {
        /* The ends share their alignment: the odd tail first, then whole doublewords. */
        for (; (n & 7) != 0; n--) {
            *--d = *--s;
        }
        for (; n != 0; n -= 8) {
            d -= 8;
            s -= 8;
            *(u64*)d = *(const u64*)s;
        }
        return dst;
    }
    for (; n != 0; n--) {
        *--d = *--s;
    }
    return dst;
}
