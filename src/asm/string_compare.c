/* SPDX-License-Identifier: CC0-1.0 */
/* The clean build's C library string comparison (CompareStrings, strcmp), in place of the
 * toolchain's hand-written assembly kept by src/sdk/string_compare.cpp. Written for this
 * project. */
#include "common.h"

/* Nonzero when one of x's eight bytes is zero, and then the lowest byte it marks (with its top
 * bit) is the first zero byte: only a zero byte both borrows in the subtraction of 0x01 from
 * every byte and has its own top bit clear, and no byte below the first zero borrows. ones holds
 * 0x01 in every byte; 0x80 in every byte is ones << 7. */
#define ZERO_BYTES(x, ones) (((x) - (ones)) & ~(x) & ((ones) << 7))

/* Inline assembly for the multimedia instruction that spreads a halfword over a doubleword,
 * which C cannot express: pcpyh (it also copies halfword 4 into the high doubleword, which is not
 * used). Two instructions make 0x01 in every byte this way, where GCC builds the constant in
 * six. */
static __inline__ u64 CopyHalfword(u32 value)
{
    u64 r;
    __asm__("pcpyh %0, %1" : "=r"(r) : "r"(value));
    return r;
}

/* Compares the NUL-terminated strings a and b as unsigned bytes. Returns a's byte minus b's
 * (-255 to 255) at the first position where they differ or where a ends, so 0 when they are
 * equal.
 *
 * When the two addresses are equally aligned within a doubleword, it compares bytes up to the
 * first 8-byte boundary, then whole doublewords (two at a time, the two of a quadword, when
 * both addresses are then 16-byte aligned) while they are equal and a's hold no NUL; the first
 * byte of the first one that differs or ends a gives the result. Such aligned reads stay inside
 * the doubleword (quadword, two at a time) holding the terminator, as retail's do (which read
 * quadwords when both addresses are 16-byte aligned, doublewords when both are 8-byte aligned,
 * and bytes otherwise). Other strings are compared byte by byte. */
s32 CompareStrings(const char* a, const char* b)
{
    const u8* p = (const u8*)a;
    const u8* q = (const u8*)b;

    if ((((uptr)p ^ (uptr)q) & 7) == 0) {
        u64 ones = CopyHalfword(0x0101);
        u64 x, y, mark;
        u32 shift;

        if ((uptr)p & 7) {
            goto align;
        }
    aligned:
        if (((uptr)p | ((uptr)p ^ (uptr)q)) & 8) {
            goto doublewords;
        }
        /* Both 16-byte aligned: two doublewords of one quadword at a time. */
        for (;;) {
            u64 x1, y1, mark1;

            x = ((const u64*)p)[0];
            y = ((const u64*)q)[0];
            x1 = ((const u64*)p)[1];
            y1 = ((const u64*)q)[1];
            mark = ZERO_BYTES(x, ones) | (x ^ y);
            mark1 = ZERO_BYTES(x1, ones) | (x1 ^ y1);
            if ((mark | mark1) != 0) {
                x = mark != 0 ? x : x1;
                y = mark != 0 ? y : y1;
                mark = mark != 0 ? mark : mark1;
                goto found;
            }
            p += 16;
            q += 16;
        }

    doublewords:
        for (;;) {
            x = *(const u64*)p;
            y = *(const u64*)q;
            mark = ZERO_BYTES(x, ones) | (x ^ y);
            if (mark != 0) {
                break;
            }
            p += 8;
            q += 8;
        }
    found:
        if (x == y) {
            return 0;   /* a ends in x, and b with it */
        }
        /* The lowest marked byte of x and y: whether the low half of the mark is clear, then of
         * the half above, and so on. */
        shift = (mark << 32 == 0) << 5;
        shift += ((mark >> shift) << 48 == 0) << 4;
        shift += ((mark >> shift) << 56 == 0) << 3;
        return (s32)(((x >> shift) & 0xFF) - ((y >> shift) & 0xFF));

    align:
        /* Bytes up to the first 8-byte boundary. */
        do {
            if (*p == 0 || *p != *q) {
                return *p - *q;
            }
            p++;
            q++;
        } while ((uptr)p & 7);
        goto aligned;
    }
    while (*p != 0 && *p == *q) {
        p++;
        q++;
    }
    return *p - *q;
}
