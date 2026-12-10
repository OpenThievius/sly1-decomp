/* SPDX-License-Identifier: CC0-1.0 */
/* The clean build's C library memory copy (CopyBytes), in place of the toolchain's hand-written
 * assembly kept by src/sdk/memory_copy.cpp. Written for this project. */
#include "common.h"

/* A quadword, moved by one 128-bit load and store (lq, sq). */
typedef unsigned int u128 __attribute__((mode(TI)));

/* A doubleword or a word at any address: GCC reads and writes a packed struct's member with
 * ldl and ldr, sdl and sdr (lwl, lwr, swl, swr), the MIPS loads and stores of the part of an
 * unaligned value that lies in each aligned doubleword (word). */
typedef struct UnalignedDword {
    u64 value;
} __attribute__((packed)) UnalignedDword;

typedef struct UnalignedWord {
    u32 value;
} __attribute__((packed)) UnalignedWord;

#define LOAD_DWORD(p) (((const UnalignedDword*)(p))->value)
#define STORE_DWORD(p, v) (((UnalignedDword*)(p))->value = (v))
#define LOAD_WORD(p) (((const UnalignedWord*)(p))->value)
#define STORE_WORD(p, v) (((UnalignedWord*)(p))->value = (v))

/* Copies n bytes from src to dst, front to back, and returns dst; n is an unsigned count.
 *
 * The result is that of a copy one byte at a time from the first byte to the last, also when
 * the ranges overlap; retail's gives the same (it copies quadwords, doublewords, then bytes when
 * both addresses are 16-byte aligned and n is at least 32, and bytes otherwise).
 *
 * When dst lies inside the source range after its start, a byte copy repeats the source's first
 * bytes through dst, reading back what it wrote: such a copy (and one onto itself) goes as
 * retail's does. Otherwise the result is the source's bytes as they were before the copy
 * (memmove's), whatever the order of the moves, as long as each piece is read before the bytes
 * after it in dst are written (dst may lie before src): up to the first 16-byte boundary of dst
 * by 1, 2, 4 and 8 bytes, then a 16-byte piece and 32-byte blocks as quadwords when src is
 * aligned too (16-byte pieces as doublewords read from any address when not), then the last 15
 * at most by 8, 4, 2 and 1 bytes. The usual case (both 16-byte aligned, a multiple of 16 bytes)
 * runs straight through; the code for the others is placed after it. */
void* CopyBytes(void* dst, const void* src, u32 n)
{
    u8* d = (u8*)dst;
    const u8* s = (const u8*)src;
    u32 blocks;

    if ((u32)((uptr)d - (uptr)s) < n) {
        goto overlapping;   /* dst inside the source range (or the same address) */
    }
    if (n < 16) {
        goto last_bytes;
    }
    if (((uptr)d | (uptr)s) & 15) {
        goto unaligned;
    }
aligned:
    if (n & 16) {
        *(u128*)d = *(const u128*)s;
        d += 16;
        s += 16;
    }
    for (blocks = n >> 5; blocks != 0; blocks--) {
        u128 q0 = ((const u128*)s)[0];
        u128 q1 = ((const u128*)s)[1];

        ((u128*)d)[0] = q0;
        ((u128*)d)[1] = q1;
        d += 32;
        s += 32;
    }
    if (n & 15) {
        goto last_bytes;
    }
    return dst;

unaligned:
    {
        u32 head = -(uptr)d & 15;

        /* Up to dst's first 16-byte boundary. */
        if (head & 1) {
            *d++ = *s++;
        }
        if (head & 2) {
            u8 b0 = s[0];
            u8 b1 = s[1];

            d[0] = b0;
            d[1] = b1;
            d += 2;
            s += 2;
        }
        if (head & 4) {
            *(u32*)d = LOAD_WORD(s);
            d += 4;
            s += 4;
        }
        if (head & 8) {
            *(u64*)d = LOAD_DWORD(s);
            d += 8;
            s += 8;
        }
        n -= head;
    }
    if (((uptr)s & 15) == 0) {
        goto aligned;
    }
    /* src not aligned with dst: doublewords read from any address. */
    blocks = n >> 4;
    if (blocks != 0) {
        do {
            u64 w0 = LOAD_DWORD(s);
            u64 w1 = LOAD_DWORD(s + 8);

            ((u64*)d)[0] = w0;
            ((u64*)d)[1] = w1;
            d += 16;
            s += 16;
        } while (--blocks != 0);
    }
    n &= 15;

last_bytes:
    /* The last bytes, or all of a copy under 16. */
    if (n & 8) {
        STORE_DWORD(d, LOAD_DWORD(s));
        d += 8;
        s += 8;
    }
    if (n & 4) {
        STORE_WORD(d, LOAD_WORD(s));
        d += 4;
        s += 4;
    }
    if (n & 2) {
        u8 b0 = s[0];
        u8 b1 = s[1];

        d[0] = b0;
        d[1] = b1;
        d += 2;
        s += 2;
    }
    if (n & 1) {
        *d = *s;
    }
    return dst;

overlapping:
    /* When both are 16-byte aligned (they are then at least 16 apart, or the same), quadwords
     * and then a doubleword, each written before the next is read; then bytes. */
    if ((((uptr)d | (uptr)s) & 15) == 0) {
        for (; n >= 16; n -= 16) {
            *(u128*)d = *(const u128*)s;
            d += 16;
            s += 16;
        }
        if (n >= 8) {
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
