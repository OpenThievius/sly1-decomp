/* SPDX-License-Identifier: CC0-1.0 */
/* The clean build's C library memory fill (FillMemory, memset), in place of the toolchain's
 * hand-written assembly kept by src/lib/memory_set.cpp. Written for this project. */
#include "common.h"

/* A quadword, stored by one 128-bit store (sq). */
typedef unsigned int u128 __attribute__((mode(TI)));

/* A doubleword or a word at any address: GCC stores a packed struct's member with sdl and sdr
 * (swl and swr), the MIPS stores of the part of an unaligned value that lies in each aligned
 * doubleword (word). */
typedef struct UnalignedDword {
    u64 value;
} __attribute__((packed)) UnalignedDword;

typedef struct UnalignedWord {
    u32 value;
} __attribute__((packed)) UnalignedWord;

#define STORE_DWORD(p, v) (((UnalignedDword*)(p))->value = (v))
#define STORE_WORD(p, v) (((UnalignedWord*)(p))->value = (v))

/* Inline assembly for the two multimedia instructions that spread a halfword over a quadword,
 * which C cannot express; each is one instruction. */

/* The low halfword of the value copied into each halfword of a doubleword: pcpyh (which also
 * copies halfword 4 into the high doubleword, which is not used). */
static __inline__ u64 CopyHalfword(u32 value)
{
    u64 r;
    __asm__("pcpyh %0, %1" : "=r"(r) : "r"(value));
    return r;
}

/* The doubleword in both halves of a quadword: pcpyld. */
static __inline__ u128 CopyLowDword(u64 value)
{
    u128 r;
    __asm__("pcpyld %0, %1, %1" : "=r"(r) : "r"(value));
    return r;
}

/* Sets n bytes at dst to value's low byte and returns dst; n is an unsigned count.
 *
 * From 16 bytes on, it stores whole quadwords from the first 16-byte boundary, four at a time,
 * and covers the bytes before that boundary and after the last whole quadword with 16 bytes
 * stored at the start and at the end (these overlap the quadwords, which only sets bytes to the
 * same value again). Shorter fills are covered the same way by two doublewords, two words, or
 * bytes. Only the n bytes are written, as by retail's, which stores quadwords, then doublewords,
 * then bytes when dst is 16-byte aligned and bytes otherwise; this one is faster at any size and
 * alignment. */
void* FillMemory(void* dst, s32 value, u32 n)
{
    u8* d = (u8*)dst;
    u8* end = d + n;
    u32 half = (u8)value;
    u64 dword;
    u128 pattern;

    half |= half << 8;
    dword = CopyHalfword(half);
    pattern = CopyLowDword(dword);
    if (n >= 16) {
        u8* stop;
        u32 rest;

        /* The usual destination is 16-byte aligned (the heap's blocks are): the code for the
         * others is placed after, out of its way. */
        if ((uptr)d & 15) {
            goto unaligned;
        }
    aligned:
        rest = end - d;
        stop = end - (rest & 63);
        while (d != stop) {
            ((u128*)d)[0] = pattern;
            ((u128*)d)[1] = pattern;
            ((u128*)d)[2] = pattern;
            ((u128*)d)[3] = pattern;
            d += 64;
        }
        if (rest & 32) {
            ((u128*)d)[0] = pattern;
            ((u128*)d)[1] = pattern;
            d += 32;
        }
        if (rest & 16) {
            *(u128*)d = pattern;
        }
        if (rest & 15) {
            STORE_DWORD(end - 16, dword);
            STORE_DWORD(end - 8, dword);
        }
        return dst;
    unaligned:
        STORE_DWORD(d, dword);
        STORE_DWORD(d + 8, dword);
        d += 16 - ((uptr)d & 15);
        goto aligned;
    } else if (n >= 8) {
        STORE_DWORD(d, dword);
        STORE_DWORD(end - 8, dword);
    } else if (n >= 4) {
        STORE_WORD(d, (u32)dword);
        STORE_WORD(end - 4, (u32)dword);
    } else {
        while (d != end) {
            *d++ = (u8)half;
        }
    }
    return dst;
}
