/* SPDX-License-Identifier: CC0-1.0 */
/* The clean build's C library bounded string copy (CopyStringBounded, strncpy), in place of the
 * hand-written assembly kept by src/lib/strncpy.c. Written for this project. */
#include "common.h"

/* 0x01 and 0x80 in every byte of a doubleword. */
#define BYTES_01 ((u64)0x01010101 << 32 | 0x01010101)
#define BYTES_80 ((u64)0x80808080 << 32 | 0x80808080)
/* Nonzero exactly when one of x's eight bytes is zero: only a zero byte both borrows in the
 * subtraction and has its own top bit clear. */
#define HAS_ZERO_BYTE(x) (((x) - BYTES_01) & ~(x) & BYTES_80)

/* Copies the string src into dst, at most n bytes; when src ends sooner, its NUL is copied and
 * the rest of the n bytes are set to zero (no NUL is added when src is n bytes or longer).
 * Returns dst; n is an unsigned count.
 *
 * When both addresses are 8-byte aligned it first copies whole doublewords holding no NUL while
 * at least 8 bytes remain, then goes on byte by byte. The copy is front to back with each
 * doubleword read before it is written, so even overlapping ranges (at least 8 apart when
 * aligned) end as a byte-by-byte copy would leave them, as retail's do. Retail moves the first
 * 16 bytes with 128-bit instructions when both addresses are 16-byte aligned, though its test of
 * that first quadword takes any byte below 0x7F for a NUL and so falls back to bytes for almost
 * every string; this one is faster there. */
char* CopyStringBounded(char* dst, const char* src, u32 n)
{
    u8* d = (u8*)dst;
    const u8* s = (const u8*)src;

    if ((((uptr)d | (uptr)s) & 7) == 0) {
        while (n >= 8) {
            u64 word = *(const u64*)s;

            if (HAS_ZERO_BYTE(word) != 0) {
                break;
            }
            *(u64*)d = word;
            d += 8;
            s += 8;
            n -= 8;
        }
    }
    while (n != 0) {
        n--;
        if ((*d++ = *s++) == 0) {
            break;
        }
    }
    while (n != 0) {
        n--;
        *d++ = 0;
    }
    return dst;
}
