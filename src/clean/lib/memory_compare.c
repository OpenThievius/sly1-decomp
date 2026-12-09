/* SPDX-License-Identifier: CC0-1.0 */
/* The clean build's C library memory comparison (CompareMemory), in place of the toolchain's
 * hand-written assembly kept by src/lib/memory_compare.cpp. Written for this project. */
#include "common.h"

/* Compares n bytes at a and b as unsigned bytes. Returns a's byte minus b's (-255 to 255) at
 * the first position where they differ, or 0 when all n are equal; n is an unsigned count.
 *
 * When both addresses are 8-byte aligned it first skips equal doublewords, which only reads
 * bytes inside the n; the first unequal doubleword (or the tail) is then compared byte by byte,
 * which gives the same result as comparing everything byte by byte. Retail skips 16 bytes at a
 * time with 128-bit loads when both are 16-byte aligned and n is at least 16; this takes twice
 * the loads on such blocks, and is faster on 8-byte aligned blocks retail compares bytewise. */
s32 CompareMemory(const void* a, const void* b, u32 n)
{
    const u8* p = (const u8*)a;
    const u8* q = (const u8*)b;

    if ((((uptr)p | (uptr)q) & 7) == 0) {
        while (n >= 8 && *(const u64*)p == *(const u64*)q) {
            p += 8;
            q += 8;
            n -= 8;
        }
    }
    for (; n != 0; n--) {
        if (*p != *q) {
            return *p - *q;
        }
        p++;
        q++;
    }
    return 0;
}
