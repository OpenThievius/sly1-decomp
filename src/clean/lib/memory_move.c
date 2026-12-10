/* SPDX-License-Identifier: CC0-1.0 */
/* The clean build's C library overlapping memory copy (MoveMemory), in place of the toolchain's
 * hand-written assembly kept by src/lib/memory_move.cpp. Written for this project. */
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

void* CopyBytes(void* dst, const void* src, u32 n);

/* Copies n bytes from src to dst so that the result is right even when the ranges overlap, and
 * returns dst; n is an unsigned count.
 *
 * When dst lies inside the source range after its start, it copies back to front (as it does
 * when the two are the same, which changes nothing); otherwise front to back, which is safe
 * there: whole quadwords itself when both addresses are 16-byte aligned and n is a multiple of
 * 16, through CopyBytes otherwise (retail's front-to-back half is the same code as CopyBytes,
 * written out again).
 *
 * Retail copies back to front byte by byte. Here the bytes go back to front in pieces, each read
 * whole before it is written, which leaves the same bytes (a piece's stores only reach source
 * bytes after it, which are already copied): down to the last 16-byte boundary of dst by 1, 2, 4
 * and 8 bytes, then a 16-byte piece and 32-byte blocks as quadwords when src is aligned too
 * (16-byte pieces as doublewords read from any address when not), then the first 15 at most by
 * 8, 4, 2 and 1 bytes. */
void* MoveMemory(void* dst, const void* src, u32 n)
{
    u8* d = (u8*)dst;
    const u8* s = (const u8*)src;
    u32 blocks;

    if ((u32)((uptr)d - (uptr)s) < n) {
        goto backward;   /* dst inside the source range (or the same address) */
    }
    if (((uptr)d | (uptr)s | n) & 15) {
        return CopyBytes(dst, src, n);
    }
    /* Both 16-byte aligned and a multiple of 16 bytes, the usual case: as CopyBytes would. */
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
    return dst;

backward:
    d += n;
    s += n;
    if (n < 16) {
        goto first_bytes;
    }
    if (((uptr)d | (uptr)s) & 15) {
        goto unaligned;
    }
aligned:
    if (n & 16) {
        d -= 16;
        s -= 16;
        *(u128*)d = *(const u128*)s;
    }
    for (blocks = n >> 5; blocks != 0; blocks--) {
        u128 q0, q1;

        d -= 32;
        s -= 32;
        q0 = ((const u128*)s)[0];
        q1 = ((const u128*)s)[1];
        ((u128*)d)[0] = q0;
        ((u128*)d)[1] = q1;
    }
    if (n & 15) {
        goto first_bytes;
    }
    return dst;

unaligned:
    {
        u32 head = (uptr)d & 15;

        /* Down to dst's last 16-byte boundary. */
        if (head & 1) {
            *--d = *--s;
        }
        if (head & 2) {
            u8 b0, b1;

            d -= 2;
            s -= 2;
            b0 = s[0];
            b1 = s[1];
            d[0] = b0;
            d[1] = b1;
        }
        if (head & 4) {
            d -= 4;
            s -= 4;
            *(u32*)d = LOAD_WORD(s);
        }
        if (head & 8) {
            d -= 8;
            s -= 8;
            *(u64*)d = LOAD_DWORD(s);
        }
        n -= head;
    }
    if (((uptr)s & 15) == 0) {
        goto aligned;
    }
    /* src not aligned with dst: doublewords read from any address. */
    for (blocks = n >> 4; blocks != 0; blocks--) {
        u64 w0, w1;

        d -= 16;
        s -= 16;
        w0 = LOAD_DWORD(s);
        w1 = LOAD_DWORD(s + 8);
        ((u64*)d)[0] = w0;
        ((u64*)d)[1] = w1;
    }

first_bytes:
    /* The first bytes, or all of a copy under 16. */
    if (n & 8) {
        d -= 8;
        s -= 8;
        STORE_DWORD(d, LOAD_DWORD(s));
    }
    if (n & 4) {
        d -= 4;
        s -= 4;
        STORE_WORD(d, LOAD_WORD(s));
    }
    if (n & 2) {
        u8 b0, b1;

        d -= 2;
        s -= 2;
        b0 = s[0];
        b1 = s[1];
        d[0] = b0;
        d[1] = b1;
    }
    if (n & 1) {
        d[-1] = s[-1];
    }
    return dst;
}
