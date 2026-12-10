/* SPDX-License-Identifier: CC0-1.0 */
/* The clean build's C library memory comparison (CompareMemory), in place of the toolchain's
 * hand-written assembly kept by src/lib/memory_compare.cpp. Written for this project. */
#include "common.h"

/* A quadword, read by one 128-bit load (lq). */
typedef unsigned int u128 __attribute__((mode(TI)));

/* A doubleword or a word at any address: GCC reads a packed struct's member with ldl and ldr
 * (lwl and lwr), the MIPS loads of the part of an unaligned value that lies in each aligned
 * doubleword (word). */
typedef struct UnalignedDword {
    u64 value;
} __attribute__((packed)) UnalignedDword;

typedef struct UnalignedWord {
    u32 value;
} __attribute__((packed)) UnalignedWord;

#define LOAD_DWORD(p) (((const UnalignedDword*)(p))->value)
#define LOAD_WORD(p) (((const UnalignedWord*)(p))->value)

/* Inline assembly for what C cannot express on 128-bit values. */

/* a ^ b: pxor. */
static __inline__ u128 XorQuad(u128 a, u128 b)
{
    u128 r;
    __asm__("pxor %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
    return r;
}

/* The two doublewords of v or-ed together, zero only when v is: pcpyud (the high doubleword
 * moved to the low) and or. */
static __inline__ u64 FoldQuad(u128 v)
{
    u64 r;
    __asm__("pcpyud %0, %1, %1\n\tor %0, %0, %1" : "=&r"(r) : "r"(v));
    return r;
}

/* a | b: por. */
static __inline__ u128 OrQuad(u128 a, u128 b)
{
    u128 r;
    __asm__("por %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
    return r;
}

/* The difference of the first unequal bytes of two unequal words (doublewords) read from
 * memory, the lowest bytes first in the little-endian order. The first unequal byte's place is
 * found without a branch: whether the low half of the bits that differ is clear, then of the
 * half above, and so on. */
static __inline__ s32 WordDifference(u32 x, u32 y)
{
    u32 differ = x ^ y;
    u32 shift = ((differ & 0xFFFF) == 0) << 4;

    shift += (((differ >> shift) & 0xFF) == 0) << 3;
    return (s32)((x >> shift) & 0xFF) - (s32)((y >> shift) & 0xFF);
}

static __inline__ s32 DwordDifference(u64 x, u64 y)
{
    u64 differ = x ^ y;
    u32 shift = ((u32)differ == 0) << 5;

    shift += ((((u32)(differ >> shift)) & 0xFFFF) == 0) << 4;
    shift += ((((u32)(differ >> shift)) & 0xFF) == 0) << 3;
    return (s32)((u32)(x >> shift) & 0xFF) - (s32)((u32)(y >> shift) & 0xFF);
}

/* Compares n bytes at a and b as unsigned bytes. Returns a's byte minus b's (-255 to 255) at
 * the first position where they differ, or 0 when all n are equal; n is an unsigned count.
 *
 * It skips equal 16-byte pieces (as quadwords, 32 bytes at a time, when both addresses are
 * 16-byte aligned; as doublewords read from any address otherwise), then compares one of 8, one
 * of 4 and up to 3 bytes as n requires; the result comes from the first unequal piece's first
 * unequal byte, which is the result of comparing byte by byte. Only the n bytes are compared,
 * and no load reaches beyond the aligned doublewords that hold them. Retail skips 16 bytes at a
 * time with 128-bit loads when both are 16-byte aligned and n is at least 16, and compares bytes
 * otherwise. */
s32 CompareMemory(const void* a, const void* b, u32 n)
{
    const u8* p = (const u8*)a;
    const u8* q = (const u8*)b;
    u64 x, y;

    if (n >= 16) {
        if ((((uptr)p | (uptr)q) & 15) == 0) {
            u32 blocks;

            if (n & 16) {
                if (FoldQuad(XorQuad(*(const u128*)p, *(const u128*)q)) != 0) {
                    goto unequal_piece;
                }
                p += 16;
                q += 16;
            }
            for (blocks = n >> 5; blocks != 0; blocks--) {
                u128 differ0 = XorQuad(((const u128*)p)[0], ((const u128*)q)[0]);
                u128 differ1 = XorQuad(((const u128*)p)[1], ((const u128*)q)[1]);

                if (FoldQuad(OrQuad(differ0, differ1)) != 0) {
                    if (FoldQuad(differ0) == 0) {
                        p += 16;
                        q += 16;
                    }
                    goto unequal_piece;
                }
                p += 32;
                q += 32;
            }
        } else {
            const u8* stop = p + (n - (n & 15));

            do {
                x = LOAD_DWORD(p);
                y = LOAD_DWORD(q);
                if (((x ^ y) | (LOAD_DWORD(p + 8) ^ LOAD_DWORD(q + 8))) != 0) {
                    goto unequal_piece;
                }
                p += 16;
                q += 16;
            } while (p != stop);
        }
        if ((n & 15) == 0) {
            return 0;
        }
    }
    if (n & 8) {
        x = LOAD_DWORD(p);
        y = LOAD_DWORD(q);
        if (x != y) {
            return DwordDifference(x, y);
        }
        p += 8;
        q += 8;
    }
    if (n & 4) {
        u32 v = LOAD_WORD(p);
        u32 w = LOAD_WORD(q);

        if (v != w) {
            return WordDifference(v, w);
        }
        p += 4;
        q += 4;
    }
    for (n &= 3; n != 0; n--) {
        if (*p != *q) {
            return *p - *q;
        }
        p++;
        q++;
    }
    return 0;

unequal_piece:
    /* The 16 bytes at p and q differ. */
    x = LOAD_DWORD(p);
    y = LOAD_DWORD(q);
    if (x == y) {
        x = LOAD_DWORD(p + 8);
        y = LOAD_DWORD(q + 8);
    }
    return DwordDifference(x, y);
}
