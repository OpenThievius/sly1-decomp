/* SPDX-License-Identifier: CC0-1.0 */
/* The clean build's C library string comparison (CompareStrings, strcmp), in place of the
 * toolchain's hand-written assembly kept by src/lib/string_compare.cpp. Written for this
 * project. */
#include "common.h"

/* 0x01 and 0x80 in every byte of a doubleword. */
#define BYTES_01 ((u64)0x01010101 << 32 | 0x01010101)
#define BYTES_80 ((u64)0x80808080 << 32 | 0x80808080)
/* Nonzero exactly when one of x's eight bytes is zero: only a zero byte both borrows in the
 * subtraction and has its own top bit clear. */
#define HAS_ZERO_BYTE(x) (((x) - BYTES_01) & ~(x) & BYTES_80)

/* Compares the NUL-terminated strings a and b as unsigned bytes. Returns a's byte minus b's
 * (-255 to 255) at the first position where they differ or where a ends, so 0 when they are
 * equal.
 *
 * When both addresses are 8-byte aligned it first skips equal doublewords that hold no NUL;
 * an equal doubleword holding a NUL means equal strings. Such aligned reads stay inside the
 * doubleword holding the terminator, as retail's do. Retail skips 16 bytes at a time with
 * 128-bit instructions when both are 16-byte aligned; this is slower on those, the same on
 * 8-byte aligned strings. */
s32 CompareStrings(const char* a, const char* b)
{
    const u8* p = (const u8*)a;
    const u8* q = (const u8*)b;

    if ((((uptr)p | (uptr)q) & 7) == 0) {
        for (;;) {
            u64 word = *(const u64*)p;

            if (word != *(const u64*)q) {
                break;
            }
            if (HAS_ZERO_BYTE(word) != 0) {
                return 0;
            }
            p += 8;
            q += 8;
        }
    }
    while (*p != 0 && *p == *q) {
        p++;
        q++;
    }
    return *p - *q;
}
