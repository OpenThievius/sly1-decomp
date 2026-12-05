/* SPDX-License-Identifier: CC0-1.0 */
/* The toolchain runtime's software floating point, single precision: the whole object,
 * 0x1FD5D0-0x1FD8A8 (pack, unpack, the conversion to an unsigned integer, and the entry that
 * packs from loose parts and the one that widens to a double). A single travels as its 32 bits.
 * C, built by cc1 (config/cflags.tsv), as the runtime was compiled (docs/TOOLCHAIN.md). Written
 * for this project from retail's code. */
#include "common.h"
#include "asm_func.h"

/* A single taken apart: its kind (0 signalling NaN, 1 quiet NaN, 2 zero, 3 finite, 4 infinity),
 * sign, unbiased exponent and fraction. */
typedef struct Packed {
    u32 kind;
    s32 sign;
    s32 exp;
    u32 mant;
} Packed;

#define IS_NAN(p) ((p)->kind < 2)
#define IS_ZERO(p) (((p)->kind ^ 2) == 0)
#define IS_INF(p) (((p)->kind ^ 4) == 0)

u64 PackDoubleFromParts(s32 kind, s32 sign, s32 exponent, u64 fraction);

/* Packs a float taken apart (kind, sign, exponent, fraction) back into its 32 bits. */
f32 PackFloat(Packed* p)
{
    union {
        f32 f;
        struct {
            u32 mant : 23;
            u32 expo : 8;
            u32 sign : 1;
        } b;
    } bits;
    u32 mant = p->mant;
    s32 expo = 0;
    u32 sign = p->sign;

    if (IS_NAN(p)) {
        expo = 0xFF;
        mant = mant | 0x100000;
    } else if (IS_INF(p)) {
        expo = 0xFF;
        mant = 0;
    } else if (IS_ZERO(p)) {
        mant = 0;
    } else if (mant != 0) {
        /* Below the smallest exponent: shifted into a denormal (or nothing); above the largest:
         * infinity; otherwise biased and rounded to nearest even on the 7 guard bits. */
        s32 e = p->exp;
        if (e < -0x7E) {
            s32 sh = -0x7E - e;
            if (sh > 0x19) {
                mant = 0;
            } else {
                mant = mant >> sh;
            }
            mant = mant >> 7;
        } else if (e >= 0x80) {
            expo = 0xFF;
            mant = 0;
        } else {
            expo = e + 0x7F;
            if ((mant & 0x7F) == 0x40) {
                if ((mant & 0x80) != 0) {
                    mant = mant + 0x40;
                }
            } else {
                mant = mant + 0x3F;
            }
            if ((s32)mant < 0) {
                mant = mant >> 1;
                expo = expo + 1;
            }
            mant = mant >> 7;
        }
    }

    bits.b.mant = mant;
    bits.b.expo = expo;
    bits.b.sign = sign;
    return bits.f;
}

/* Takes a float's 32 bits apart into kind, sign, unbiased exponent and fraction. */
void UnpackFloat(u32* src, Packed* out)
{
    u32 bits = *src;
    u32 exp = bits >> 23;
    u32 mant = bits & 0x7FFFFF;

    exp &= 0xFF;

    /* Exponent 0: zero (denormals too); all ones: infinity or a NaN (quiet when the top fraction
     * bit is set); otherwise the implicit bit and 7 guard bits added. */
    out->sign = bits >> 31;
    if (exp == 0) {
        out->kind = 2;
        return;
    }
    if (exp == 0xFF) {
        if (mant == 0) {
            out->kind = 4;
            return;
        }
        if ((mant & 0x100000) != 0) {
            out->kind = 1;
        } else {
            out->kind = 0;
        }
        out->mant = mant;
        return;
    }
    out->exp = exp - 0x7F;
    out->kind = 3;
    out->mant = (mant << 7) | 0x40000000;
}

LINKER_REMNANT(func_001FD770);

/* Converts a float to an unsigned 32-bit integer (CancelPauseMenuPage calls it). */
u32 ConvertFloatToU32(f32 value)
{
    f32 in = value;
    Packed p;

    UnpackFloat((u32*)&in, &p);
    /* Zero, NaN and negative values give 0, infinity and values from 2^32 on the largest value. */
    if ((p.kind ^ 2) == 0) {
        return 0;
    }
    if (p.kind < 2) {
        return 0;
    }
    if (p.sign != 0) {
        return 0;
    }
    if ((p.kind ^ 4) == 0) {
        return 0xFFFFFFFFu;
    }
    if (p.exp < 0) {
        return 0;
    }
    if (p.exp >= 0x20) {
        return 0xFFFFFFFFu;
    }
    if (p.exp >= 0x1F) {
        return p.mant << (p.exp - 0x1E);
    }
    return p.mant >> (0x1E - p.exp);
}

/* Packs a float from a kind, sign, exponent and fraction passed as loose arguments (the double to
 * float conversion calls it). */
f32 PackFloatFromParts(s32 kind, s32 sign, s32 exponent, s32 fraction)
{
    Packed args;

    args.kind = kind;
    args.sign = sign;
    args.exp = exponent;
    args.mant = fraction;
    return PackFloat(&args);
}

/* Unpacks a float and packs its parts as a double with PackDoubleFromParts, the fraction shifted
 * up 30 bits. */
u64 ConvertFloatToDouble(f32 x)
{
    Packed v;

    UnpackFloat((u32*)&x, &v);
    return PackDoubleFromParts(v.kind, v.sign, v.exp, (u64)v.mant << 30);
}
