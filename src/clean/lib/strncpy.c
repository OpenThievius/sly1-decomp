/* SPDX-License-Identifier: CC0-1.0 */
/* The clean build's C library bounded string copy (CopyStringBounded, strncpy), in place of the
 * hand-written assembly kept by src/lib/strncpy.c. Written for this project. */
#include "common.h"

/* A doubleword at any address: GCC writes a packed struct's member with sdl and sdr, the MIPS
 * stores of the part of an unaligned doubleword that lies in each aligned one. */
typedef struct UnalignedDword {
    u64 value;
} __attribute__((packed)) UnalignedDword;

#define STORE_DWORD(p, v) (((UnalignedDword*)(p))->value = (v))

/* Nonzero when one of x's eight bytes is zero, and then the lowest byte it marks (with its top
 * bit) is the first zero byte: only a zero byte both borrows in the subtraction of 0x01 from
 * every byte and has its own top bit clear, and no byte below the first zero borrows. ones holds
 * 0x01 in every byte; 0x80 in every byte is ones << 7. */
#define ZERO_BYTES(x, ones) (((x) - (ones)) & ~(x) & ((ones) << 7))
/* x's bytes before the first zero one that zeros marks, the others cleared: the mask below the
 * lowest marked bit's byte. */
#define BEFORE_ZERO(x, zeros) ((x) & ((((zeros) & -(zeros)) >> 7) - 1))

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

void* FillMemory(void* dst, s32 value, u32 n);

/* Copies the string src into dst, at most n bytes; when src ends sooner, its NUL is copied and
 * the rest of the n bytes are set to zero (no NUL is added when src is n bytes or longer).
 * Returns dst; n is an unsigned count.
 *
 * It copies bytes up to src's first 8-byte boundary, then whole doublewords while at least 8
 * bytes remain: one holding no NUL is stored as it is (at any address of dst), and the one
 * holding the NUL is stored with the bytes after the NUL cleared, which are the first of the
 * zeros that follow. The rest, and any bytes left, go byte by byte, and the zeros after the NUL
 * are set by FillMemory. src is read only in aligned doublewords up to the one holding the NUL,
 * as retail's reads it (retail moves the first 16 bytes with 128-bit instructions when both
 * addresses are 16-byte aligned, then doublewords when both are 8-byte aligned, and bytes
 * otherwise, and sets the zeros byte by byte). Each doubleword is read before it is written, so
 * overlapping ranges end as a copy byte by byte from the front would leave them, as retail's do,
 * when dst does not lie 1 to 7 bytes after src: such a copy goes byte by byte. */
char* CopyStringBounded(char* dst, const char* src, u32 n)
{
    u8* d = (u8*)dst;
    const u8* s = (const u8*)src;
    u64 ones, x, zeros;

    if ((u32)((uptr)d - (uptr)s) - 1 < 7) {
        goto bytes;
    }
    for (; ((uptr)s & 7) != 0; n--) {
        if (n == 0) {
            return dst;
        }
        if ((*d++ = *s++) == 0) {
            n--;
            goto zeros;
        }
    }
    ones = CopyHalfword(0x0101);
    if ((uptr)d & 7) {
        goto unaligned;
    }
    for (; n >= 8; n -= 8) {
        x = *(const u64*)s;
        zeros = ZERO_BYTES(x, ones);
        if (zeros != 0) {
            *(u64*)d = BEFORE_ZERO(x, zeros);
            d += 8;
            n -= 8;
            goto zeros;
        }
        *(u64*)d = x;
        d += 8;
        s += 8;
    }
    goto bytes;

unaligned:
    for (; n >= 8; n -= 8) {
        x = *(const u64*)s;
        zeros = ZERO_BYTES(x, ones);
        if (zeros != 0) {
            STORE_DWORD(d, BEFORE_ZERO(x, zeros));
            d += 8;
            n -= 8;
            goto zeros;
        }
        STORE_DWORD(d, x);
        d += 8;
        s += 8;
    }

bytes:
    while (n != 0) {
        n--;
        if ((*d++ = *s++) == 0) {
            break;
        }
    }
zeros:
    if (n != 0) {
        FillMemory(d, 0, n);
    }
    return dst;
}
