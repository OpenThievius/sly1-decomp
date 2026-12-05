/* SPDX-License-Identifier: CC0-1.0 */
/* The toolchain runtime's software floating point, single precision: the whole object,
 * 0x1FD5D0-0x1FD8A8 (pack, unpack, the conversion to an unsigned integer, and the entry that
 * packs from loose parts and the one that widens to a double). A single travels as its 32 bits.
 * C, built by cc1 (config/cflags.tsv), as the runtime was compiled (docs/TOOLCHAIN.md). Written
 * for this project from retail's code. */
#include "common.h"
#include "asm_func.h"

/* What a single taken apart holds, in libgcc fp-bit's order. */
enum FloatClass {
    FLOAT_CLASS_SNAN = 0,     /* signalling NaN */
    FLOAT_CLASS_QNAN = 1,     /* quiet NaN */
    FLOAT_CLASS_ZERO = 2,     /* zero (denormals are read as zero) */
    FLOAT_CLASS_NUMBER = 3,   /* finite, non-zero */
    FLOAT_CLASS_INFINITY = 4
};

#define FLOAT_EXP_BIAS 0x7F       /* the exponent field's bias */
#define FLOAT_EXP_ALL_ONES 0xFF   /* the exponent field of infinity and NaN */
#define FLOAT_EXP_MIN (-0x7E)     /* the smallest normal unbiased exponent */
#define FLOAT_EXP_LIMIT 0x80      /* unbiased exponents from here on overflow to infinity */
#define FLOAT_FRAC_MASK 0x7FFFFF  /* the 23 stored fraction bits */
#define FLOAT_QUIET_NAN_BIT 0x100000 /* the fraction bit fp-bit takes as "quiet" (its QUIET_NAN) */
#define FLOAT_GUARD_BITS 7        /* a taken-apart fraction carries 7 rounding bits below the stored ones */
#define FLOAT_GUARD_MASK 0x7F
#define FLOAT_GUARD_HALF 0x40     /* exactly half a unit in the last place */
#define FLOAT_IMPLICIT_BIT 0x40000000 /* the implicit leading one, bit 30 of a taken-apart fraction */

/* A single taken apart: its class (FloatClass), sign, unbiased exponent and fraction (the implicit
 * one at bit 30, FLOAT_GUARD_BITS rounding bits at the bottom). */
typedef struct Packed {
    u32 kind;
    s32 sign;
    s32 exp;
    u32 mant;
} Packed;

#define IS_NAN(p) ((p)->kind < FLOAT_CLASS_ZERO)
#define IS_ZERO(p) (((p)->kind ^ FLOAT_CLASS_ZERO) == 0)
#define IS_INF(p) (((p)->kind ^ FLOAT_CLASS_INFINITY) == 0)

u64 PackDoubleFromParts(s32 kind, s32 sign, s32 exponent, u64 fraction);

/* Packs a float taken apart (kind, sign, exponent, fraction) back into its 32 bits. */
f32 PackFloat(Packed* parts)
{
    union {
        f32 f;
        struct {
            u32 mant : 23;
            u32 expo : 8;
            u32 sign : 1;
        } b;
    } bits;
    u32 mant = parts->mant;
    s32 expo = 0;
    u32 sign = parts->sign;

    if (IS_NAN(parts)) {
        expo = FLOAT_EXP_ALL_ONES;
        mant = mant | FLOAT_QUIET_NAN_BIT;
    } else if (IS_INF(parts)) {
        expo = FLOAT_EXP_ALL_ONES;
        mant = 0;
    } else if (IS_ZERO(parts)) {
        mant = 0;
    } else if (mant != 0) {
        /* Below the smallest exponent: shifted into a denormal (or nothing); above the largest:
         * infinity; otherwise biased and rounded to nearest even on the 7 guard bits. */
        s32 exponent = parts->exp;
        if (exponent < FLOAT_EXP_MIN) {
            /* Shifted into a denormal; past 25 bits nothing of the fraction would be left */
            s32 shift = FLOAT_EXP_MIN - exponent;
            if (shift > 0x19) {
                mant = 0;
            } else {
                mant = mant >> shift;
            }
            mant = mant >> FLOAT_GUARD_BITS;
        } else if (exponent >= FLOAT_EXP_LIMIT) {
            expo = FLOAT_EXP_ALL_ONES;
            mant = 0;
        } else {
            expo = exponent + FLOAT_EXP_BIAS;
            /* A tie rounds up only when the last kept bit is odd; anything else rounds to nearest */
            if ((mant & FLOAT_GUARD_MASK) == FLOAT_GUARD_HALF) {
                if ((mant & (1 << FLOAT_GUARD_BITS)) != 0) {
                    mant = mant + FLOAT_GUARD_HALF;
                }
            } else {
                mant = mant + (FLOAT_GUARD_HALF - 1);
            }
            /* A carry out of bit 30 renormalises */
            if ((s32)mant < 0) {
                mant = mant >> 1;
                expo = expo + 1;
            }
            mant = mant >> FLOAT_GUARD_BITS;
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
    u32 mant = bits & FLOAT_FRAC_MASK;

    exp &= FLOAT_EXP_ALL_ONES;

    /* Exponent 0: zero (denormals too); all ones: infinity or a NaN (quiet when the top fraction
     * bit is set); otherwise the implicit bit and 7 guard bits added. */
    out->sign = bits >> 31;
    if (exp == 0) {
        out->kind = FLOAT_CLASS_ZERO;
        return;
    }
    if (exp == FLOAT_EXP_ALL_ONES) {
        if (mant == 0) {
            out->kind = FLOAT_CLASS_INFINITY;
            return;
        }
        if ((mant & FLOAT_QUIET_NAN_BIT) != 0) {
            out->kind = FLOAT_CLASS_QNAN;
        } else {
            out->kind = FLOAT_CLASS_SNAN;
        }
        out->mant = mant;
        return;
    }
    out->exp = exp - FLOAT_EXP_BIAS;
    out->kind = FLOAT_CLASS_NUMBER;
    out->mant = (mant << FLOAT_GUARD_BITS) | FLOAT_IMPLICIT_BIT;
}

LINKER_REMNANT(func_001FD770);

/* Converts a float to an unsigned 32-bit integer (CancelPauseMenuPage calls it). */
u32 ConvertFloatToU32(f32 value)
{
    f32 bits = value;
    Packed parts;

    UnpackFloat((u32*)&bits, &parts);
    /* Zero, NaN and negative values give 0, infinity and values from 2^32 on the largest value. */
    if (IS_ZERO(&parts)) {
        return 0;
    }
    if (IS_NAN(&parts)) {
        return 0;
    }
    if (parts.sign != 0) {
        return 0;
    }
    if (IS_INF(&parts)) {
        return 0xFFFFFFFFu;
    }
    if (parts.exp < 0) {
        return 0;
    }
    if (parts.exp >= 32) {
        return 0xFFFFFFFFu;
    }
    /* The fraction's leading one sits at bit 30: shift it to bit exp */
    if (parts.exp >= 31) {
        return parts.mant << (parts.exp - 30);
    }
    return parts.mant >> (30 - parts.exp);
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
    Packed parts;

    UnpackFloat((u32*)&x, &parts);
    /* A double's taken-apart fraction has its leading one at bit 60 */
    return PackDoubleFromParts(parts.kind, parts.sign, parts.exp, (u64)parts.mant << 30);
}
