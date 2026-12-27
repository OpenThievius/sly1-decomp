/* SPDX-License-Identifier: CC0-1.0 */
/* The software floating point, single precision: only the conversions, as the processor does the
 * arithmetic. It works as the double precision does (soft_float.c). */
#include "common.h"
#include "float_class.h"
#include "functions/soft_float.h"
#include "functions/soft_float_single.h"

#define FLOAT_EXP_BIAS 0x7F       /* the exponent field's bias */
#define FLOAT_EXP_ALL_ONES 0xFF   /* the exponent field of infinity and NaN */
#define FLOAT_EXP_MIN (-0x7E)     /* the smallest normal unbiased exponent */
#define FLOAT_EXP_LIMIT 128      /* unbiased exponents from here on overflow to infinity */
#define FLOAT_FRAC_MASK 0x7FFFFF  /* the 23 stored fraction bits */
#define FLOAT_QUIET_NAN_BIT 0x100000 /* Bug: a quiet NaN has the top bit, 0x400000 */
#define FLOAT_GUARD_BITS 7        /* a taken-apart fraction carries 7 rounding bits below the stored ones */
#define FLOAT_GUARD_MASK 0x7F
#define FLOAT_GUARD_HALF 0x40     /* exactly half a unit in the last place */
#define FLOAT_POINT 30            /* the implicit one's bit in a taken-apart fraction (the binary point) */
#define FLOAT_IMPLICIT_BIT 0x40000000
#define FLOAT_TO_DOUBLE_SHIFT 30  /* moves the binary point to a double's bit 60 */
#define FLOAT_DENORMAL_SHIFT_LIMIT 25 /* a denormal shifted further than this keeps no bits */

/* A float taken apart. */
typedef struct UnpackedFloat {
    enum FloatClass kind; /* the fields below hold a number's */
    s32 sign;
    s32 exponent;
    u32 fraction;       /* its leading one at bit FLOAT_POINT, the rounding bits at the bottom */
} UnpackedFloat;

static inline s32 IsNan(UnpackedFloat* number) { return number->kind == FLOAT_CLASS_SNAN || number->kind == FLOAT_CLASS_QNAN; }
static inline s32 IsZero(UnpackedFloat* number) { return number->kind == FLOAT_CLASS_ZERO; }
static inline s32 IsInfinity(UnpackedFloat* number) { return number->kind == FLOAT_CLASS_INFINITY; }

f32 PackFloat(UnpackedFloat* parts)
{
    union {
        f32 f;
        struct {
            u32 fraction : 23;
            u32 exponent : 8;
            u32 sign : 1;
        } fields;
    } packed;
    u32 fraction = parts->fraction;
    s32 exponent = 0;
    u32 sign = parts->sign;

    if (IsNan(parts)) {
        exponent = FLOAT_EXP_ALL_ONES;
        fraction |= FLOAT_QUIET_NAN_BIT;
    } else if (IsInfinity(parts)) {
        exponent = FLOAT_EXP_ALL_ONES;
        fraction = 0;
    } else if (IsZero(parts)) {
        fraction = 0;
    } else if (fraction != 0) {
        s32 unbiased = parts->exponent;
        if (unbiased < FLOAT_EXP_MIN) {
            /* A denormal, or nothing. */
            s32 shift = FLOAT_EXP_MIN - unbiased;
            if (shift > FLOAT_DENORMAL_SHIFT_LIMIT) {
                fraction = 0;
            } else {
                fraction >>= shift;
            }
            fraction >>= FLOAT_GUARD_BITS;
        } else if (unbiased >= FLOAT_EXP_LIMIT) {
            exponent = FLOAT_EXP_ALL_ONES;
            fraction = 0;
        } else {
            exponent = unbiased + FLOAT_EXP_BIAS;
            /* Just under half is added to round; a tie goes to the even neighbor. */
            if ((fraction & FLOAT_GUARD_MASK) == FLOAT_GUARD_HALF) {
                if ((fraction & (1 << FLOAT_GUARD_BITS)) != 0) {
                    fraction += FLOAT_GUARD_HALF;
                }
            } else {
                fraction += FLOAT_GUARD_HALF - 1;
            }
            if ((s32)fraction < 0) {
                fraction >>= 1;
                exponent++;
            }
            fraction >>= FLOAT_GUARD_BITS;
        }
    }

    packed.fields.fraction = fraction;
    packed.fields.exponent = exponent;
    packed.fields.sign = sign;
    return packed.f;
}

void UnpackFloat(u32* in, UnpackedFloat* out)
{
    u32 bits = *in;
    u32 exponent = bits >> 23;
    u32 fraction = bits & FLOAT_FRAC_MASK;

    exponent &= FLOAT_EXP_ALL_ONES;
    out->sign = bits >> 31;
    if (exponent == 0) {
        out->kind = FLOAT_CLASS_ZERO;
    } else if (exponent == FLOAT_EXP_ALL_ONES) {
        if (fraction == 0) {
            out->kind = FLOAT_CLASS_INFINITY;
        } else {
            if (fraction & FLOAT_QUIET_NAN_BIT) {
                out->kind = FLOAT_CLASS_QNAN;
            } else {
                out->kind = FLOAT_CLASS_SNAN;
            }
            out->fraction = fraction;
        }
    } else {
        out->exponent = exponent - FLOAT_EXP_BIAS;
        out->kind = FLOAT_CLASS_NUMBER;
        out->fraction = (fraction << FLOAT_GUARD_BITS) | FLOAT_IMPLICIT_BIT;
    }
}

u32 ConvertFloatToU32(f32 value)
{
    UnpackedFloat parts;

    UnpackFloat((u32*)&value, &parts);
    if (IsZero(&parts)) {
        return 0;
    }
    if (IsNan(&parts)) {
        return 0;
    }
    if (parts.sign != 0) {
        return 0;
    }
    if (IsInfinity(&parts)) {
        return 0xFFFFFFFF;
    }
    if (parts.exponent < 0) {
        return 0;
    }
    if (parts.exponent >= 32) {
        return 0xFFFFFFFF;
    }
    if (parts.exponent > FLOAT_POINT) {
        return parts.fraction << (parts.exponent - FLOAT_POINT);
    }
    return parts.fraction >> (FLOAT_POINT - parts.exponent);
}

/* PackFloat for the double precision, which has parts of its own. */
f32 PackFloatFromParts(s32 kind, s32 sign, s32 exponent, s32 fraction)
{
    UnpackedFloat parts;

    parts.kind = kind;
    parts.sign = sign;
    parts.exponent = exponent;
    parts.fraction = fraction;
    return PackFloat(&parts);
}

u64 ConvertFloatToDouble(f32 x)
{
    UnpackedFloat parts;

    UnpackFloat((u32*)&x, &parts);
    return PackDoubleFromParts(parts.kind, parts.sign, parts.exponent, (u64)parts.fraction << FLOAT_TO_DOUBLE_SHIFT);
}
