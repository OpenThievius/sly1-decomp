/* SPDX-License-Identifier: CC0-1.0 */
/* The software floating point, double precision. A double is taken apart into its sign, exponent and
 * fraction, worked on, and packed again with rounding to the nearest, ties to even. The functions
 * take and give a double as its 64 bits. */
#include "common.h"
#include "float_class.h"
#include "functions/multiply.h"
#include "functions/soft_float.h"
#include "functions/soft_float_single.h"

#define DOUBLE_EXP_BIAS 0x3FF       /* the exponent field's bias */
#define DOUBLE_EXP_ALL_ONES 0x7FF   /* the exponent field of infinity and NaN */
#define DOUBLE_EXP_MIN (-0x3FE)     /* the smallest normal unbiased exponent */
#define DOUBLE_EXP_LIMIT 1024      /* unbiased exponents from here on overflow to infinity */
#define DOUBLE_FRAC_BITS 52         /* the stored fraction bits */
#define DOUBLE_FRAC_MASK 0x000FFFFFFFFFFFFFull
#define DOUBLE_QUIET_NAN_BIT 0x0008000000000000ull /* a fraction's top bit: set in a quiet NaN */
#define DOUBLE_GUARD_BITS 8         /* a taken-apart fraction carries 8 rounding bits below the stored ones */
#define DOUBLE_GUARD_MASK 0xFF
#define DOUBLE_GUARD_HALF 0x80      /* exactly half a unit in the last place */
#define DOUBLE_POINT 60             /* the implicit one's bit in a taken-apart fraction (the binary point) */
#define DOUBLE_IMPLICIT_BIT 0x1000000000000000ull
#define DOUBLE_CARRY_BIT 0x2000000000000000ull /* a sum or rounding carried past the implicit one */
#define DOUBLE_DENORMAL_SHIFT_LIMIT 56 /* a denormal shifted further than this keeps no bits */
#define DOUBLE_BITS_INT_MIN 0xC1E0000000000000ULL /* -2^31, the one s32 whose magnitude does not fit */
#define DOUBLE_TO_FLOAT_SHIFT 30    /* moves the binary point from bit 60 to the single's bit 30 */
#define DOUBLE_TO_FLOAT_DROPPED 0x3FFFFFFFULL /* the fraction bits that shift drops */

/* A double taken apart. */
typedef struct UnpackedDouble {
    enum FloatClass kind; /* the fields below hold a number's */
    s32 sign;           /* 1 for a negative */
    s32 exponent;
    union {
        u64 bits;       /* its leading one at bit DOUBLE_POINT, the rounding bits at the bottom */
        u32 words[2];
    } fraction;
} UnpackedDouble;

static inline s32 IsNan(UnpackedDouble* number) { return number->kind == FLOAT_CLASS_SNAN || number->kind == FLOAT_CLASS_QNAN; }
static inline s32 IsZero(UnpackedDouble* number) { return number->kind == FLOAT_CLASS_ZERO; }
static inline s32 IsInfinity(UnpackedDouble* number) { return number->kind == FLOAT_CLASS_INFINITY; }

/* Whether denormals count as zero. */
#define FLUSH_DENORMALS 1

/* The result of an invalid operation, such as infinity less infinity. */
static UnpackedDouble g_invalidOperationNan;

u64 PackDouble(UnpackedDouble* parts)
{
    union {
        u64 bits;
        struct {
            u64 fraction : 52;
            u64 exponent : 11;
            u64 sign : 1;
        } fields;
    } packed;
    u64 fraction = parts->fraction.bits;
    s32 exponent = 0;
    u32 sign = parts->sign;

    if (IsNan(parts)) {
        exponent = DOUBLE_EXP_ALL_ONES;
        fraction |= DOUBLE_QUIET_NAN_BIT;
    } else if (IsInfinity(parts)) {
        exponent = DOUBLE_EXP_ALL_ONES;
        fraction = 0;
    } else if (IsZero(parts)) {
        fraction = 0;
    } else if (fraction != 0) {
        s32 unbiased = parts->exponent;
        if (unbiased < DOUBLE_EXP_MIN) {
            /* A denormal, or nothing. */
            s32 shift = DOUBLE_EXP_MIN - unbiased;
            if (shift > DOUBLE_DENORMAL_SHIFT_LIMIT) {
                fraction = 0;
            } else {
                fraction >>= shift;
            }
            fraction >>= DOUBLE_GUARD_BITS;
        } else if (unbiased >= DOUBLE_EXP_LIMIT) {
            exponent = DOUBLE_EXP_ALL_ONES;
            fraction = 0;
        } else {
            exponent = unbiased + DOUBLE_EXP_BIAS;
            /* Just under half is added to round; a tie goes to the even neighbor. */
            if ((fraction & DOUBLE_GUARD_MASK) == DOUBLE_GUARD_HALF) {
                if ((fraction & (DOUBLE_GUARD_MASK + 1)) != 0) {
                    fraction += DOUBLE_GUARD_HALF;
                }
            } else {
                fraction += DOUBLE_GUARD_HALF - 1;
            }
            if (fraction >= DOUBLE_CARRY_BIT) {
                fraction >>= 1;
                exponent++;
            }
            fraction >>= DOUBLE_GUARD_BITS;
        }
    }

    packed.fields.fraction = fraction;
    packed.fields.exponent = exponent;
    packed.fields.sign = sign;
    return packed.bits;
}

void UnpackDouble(u64* in, UnpackedDouble* out)
{
    u64 bits = *in;
    u64 fraction = bits & DOUBLE_FRAC_MASK;
    s32 exponent = (s32)(bits >> DOUBLE_FRAC_BITS) & DOUBLE_EXP_ALL_ONES;

    out->sign = (s32)(bits >> 63);
    if (exponent == 0) {
        if (FLUSH_DENORMALS || fraction == 0) {
            out->kind = FLOAT_CLASS_ZERO;
        } else {
            out->kind = FLOAT_CLASS_NUMBER;
            exponent = DOUBLE_EXP_MIN;
            fraction <<= DOUBLE_GUARD_BITS;
            while (fraction < DOUBLE_IMPLICIT_BIT) {
                fraction <<= 1;
                exponent--;
            }
            out->exponent = exponent;
            out->fraction.bits = fraction;
        }
    } else if (exponent == DOUBLE_EXP_ALL_ONES) {
        if (fraction == 0) {
            out->kind = FLOAT_CLASS_INFINITY;
        } else {
            if (fraction & DOUBLE_QUIET_NAN_BIT) {
                out->kind = FLOAT_CLASS_QNAN;
            } else {
                out->kind = FLOAT_CLASS_SNAN;
            }
            out->fraction.bits = fraction;
        }
    } else {
        out->exponent = exponent - DOUBLE_EXP_BIAS;
        out->kind = FLOAT_CLASS_NUMBER;
        out->fraction.bits = (fraction << DOUBLE_GUARD_BITS) | DOUBLE_IMPLICIT_BIT;
    }
}

/* Adds two numbers. The sum is in one of them, or in `result`. */
UnpackedDouble* AddUnpackedDoubles(UnpackedDouble* a, UnpackedDouble* b, UnpackedDouble* result)
{
    s32 aExponent, bExponent;
    u64 aFraction, bFraction;
    s64 difference;
    s32 exponentGap;

    if (IsNan(a)) {
        return a;
    }
    if (IsNan(b)) {
        return b;
    }
    if (IsInfinity(a)) {
        if (IsInfinity(b) && a->sign != b->sign) {
            return &g_invalidOperationNan;
        }
        return a;
    }
    if (IsInfinity(b)) {
        return b;
    }
    if (IsZero(b)) {
        if (IsZero(a)) {
            *result = *a;
            result->sign = a->sign & b->sign;
            return result;
        }
        return a;
    }
    if (IsZero(a)) {
        return b;
    }

    /* Shift the number of the smaller exponent down to the other's; its lowest bit stays set when bits
     * below it were lost. */
    aExponent = a->exponent;
    bExponent = b->exponent;
    aFraction = a->fraction.bits;
    bFraction = b->fraction.bits;
    exponentGap = aExponent - bExponent;
    if (exponentGap < 0) {
        exponentGap = -exponentGap;
    }
    if (exponentGap < 64) {
        while (aExponent > bExponent) {
            bExponent++;
            bFraction = (bFraction & 1) | (bFraction >> 1);
        }
        while (bExponent > aExponent) {
            aExponent++;
            aFraction = (aFraction & 1) | (aFraction >> 1);
        }
    } else {
        if (aExponent > bExponent) {
            bFraction = 0;
        } else {
            aExponent = bExponent;
            aFraction = 0;
        }
    }
    if (a->sign != b->sign) {
        if (a->sign) {
            difference = -aFraction + bFraction;
        } else {
            difference = aFraction - bFraction;
        }
        if (difference >= 0) {
            result->sign = 0;
            result->exponent = aExponent;
            result->fraction.bits = difference;
        } else {
            result->sign = 1;
            result->exponent = aExponent;
            result->fraction.bits = -difference;
        }
        while (result->fraction.bits < DOUBLE_IMPLICIT_BIT && result->fraction.bits != 0) {
            result->fraction.bits <<= 1;
            result->exponent--;
        }
    } else {
        result->sign = a->sign;
        result->exponent = aExponent;
        result->fraction.bits = aFraction + bFraction;
    }
    result->kind = FLOAT_CLASS_NUMBER;
    if (result->fraction.bits >= DOUBLE_CARRY_BIT) {
        result->fraction.bits = (result->fraction.bits & 1) | (result->fraction.bits >> 1);
        result->exponent++;
    }
    return result;
}

u64 AddDoubles(u64 aBits, u64 bBits)
{
    UnpackedDouble a;
    UnpackedDouble b;
    UnpackedDouble sum;

    UnpackDouble(&aBits, &a);
    UnpackDouble(&bBits, &b);
    return PackDouble(AddUnpackedDoubles(&a, &b, &sum));
}

u64 SubtractDoubles(u64 aBits, u64 bBits)
{
    UnpackedDouble a;
    UnpackedDouble b;
    UnpackedDouble difference;

    UnpackDouble(&aBits, &a);
    UnpackDouble(&bBits, &b);
    b.sign ^= 1;
    return PackDouble(AddUnpackedDoubles(&a, &b, &difference));
}

/* Multiplies two numbers. The product is in one of them, or in `result`. */
static inline UnpackedDouble* Multiply(UnpackedDouble* a, UnpackedDouble* b, UnpackedDouble* result)
{
    u64 high;
    u64 low;
    u64 aLow, aHigh, bLow, bHigh;
    u64 prodLoLo, prodHiLo, prodLoHi, prodHiHi;
    u64 middle, productHigh, productLow;

    if (IsNan(a)) {
        a->sign = a->sign != b->sign;
        return a;
    }
    if (IsNan(b)) {
        b->sign = a->sign != b->sign;
        return b;
    }
    if (IsInfinity(a)) {
        if (IsZero(b)) {
            return &g_invalidOperationNan;
        }
        a->sign = a->sign != b->sign;
        return a;
    }
    if (IsInfinity(b)) {
        if (IsZero(a)) {
            return &g_invalidOperationNan;
        }
        b->sign = a->sign != b->sign;
        return b;
    }
    if (IsZero(a)) {
        a->sign = a->sign != b->sign;
        return a;
    }
    if (IsZero(b)) {
        b->sign = a->sign != b->sign;
        return b;
    }
    /* The 128-bit product of the fractions, in two halves, from four products of 32 bits each. */
    aLow = a->fraction.bits & 0xFFFFFFFF;
    aHigh = a->fraction.bits >> 32;
    bLow = b->fraction.bits & 0xFFFFFFFF;
    bHigh = b->fraction.bits >> 32;
    prodLoLo = MultiplySigned64(bLow, aLow);
    prodHiLo = MultiplySigned64(bHigh, aLow);
    prodLoHi = MultiplySigned64(bLow, aHigh);
    prodHiHi = MultiplySigned64(bHigh, aHigh);
    middle = prodHiLo + prodLoHi;
    productHigh = 0;
    if (middle < prodHiLo) {
        productHigh += (u64)1 << 32;
    }
    productLow = prodLoLo + (middle << 32);
    if (productLow < prodLoLo) {
        productHigh++;
    }
    productHigh += ((middle >> 32) & 0xFFFFFFFF) + prodHiHi;
    high = productHigh;
    low = productLow;
    /* The product's point is at bit 120, bit 56 of the high half, 4 below DOUBLE_POINT. */
    result->exponent = a->exponent + b->exponent + 4;
    result->sign = a->sign != b->sign;
    while (high >= DOUBLE_CARRY_BIT) {
        result->exponent++;
        if (high & 1) {
            low >>= 1;
            low |= 0x8000000000000000ull;
        }
        high >>= 1;
    }
    while (high < DOUBLE_IMPLICIT_BIT) {
        result->exponent--;
        high <<= 1;
        if (low & 0x8000000000000000ull) {
            high |= 1;
        }
        low <<= 1;
    }
    if ((high & DOUBLE_GUARD_MASK) == DOUBLE_GUARD_HALF) {
        if (high & (DOUBLE_GUARD_MASK + 1)) {
            high += DOUBLE_GUARD_HALF;
        } else if (low) {
            high += DOUBLE_GUARD_HALF;
        }
    }
    result->fraction.bits = high;
    result->kind = FLOAT_CLASS_NUMBER;
    return result;
}

u64 MultiplyDoubles(u64 aBits, u64 bBits)
{
    UnpackedDouble a;
    UnpackedDouble b;
    UnpackedDouble product;

    UnpackDouble(&aBits, &a);
    UnpackDouble(&bBits, &b);
    return PackDouble(Multiply(&a, &b, &product));
}

/* Divides two numbers. The quotient is in the first. */
static inline UnpackedDouble* Divide(UnpackedDouble* a, UnpackedDouble* b)
{
    u64 remainder;
    u64 divisor;
    u64 quotientBit;
    u64 quotient;

    if (IsNan(a)) {
        return a;
    }
    if (IsNan(b)) {
        return b;
    }
    a->sign ^= b->sign;
    if (IsInfinity(a) || IsZero(a)) {
        if (a->kind == b->kind) {
            return &g_invalidOperationNan;
        }
        return a;
    }
    if (IsInfinity(b)) {
        a->fraction.bits = 0;
        a->exponent = 0;
        return a;
    }
    if (IsZero(b)) {
        a->kind = FLOAT_CLASS_INFINITY;
        return a;
    }
    /* Long division, one bit of the quotient at a time. */
    a->exponent -= b->exponent;
    remainder = a->fraction.bits;
    divisor = b->fraction.bits;
    if (remainder < divisor) {
        a->exponent--;
        remainder <<= 1;
    }
    quotientBit = DOUBLE_IMPLICIT_BIT;
    quotient = 0;
    while (quotientBit) {
        if (remainder >= divisor) {
            quotient |= quotientBit;
            remainder -= divisor;
        }
        quotientBit >>= 1;
        remainder <<= 1;
    }
    if ((quotient & DOUBLE_GUARD_MASK) == DOUBLE_GUARD_HALF) {
        if (quotient & (DOUBLE_GUARD_MASK + 1)) {
            quotient += DOUBLE_GUARD_HALF;
        } else if (remainder) {
            quotient += DOUBLE_GUARD_HALF;
        }
    }
    a->fraction.bits = quotient;
    return a;
}

u64 DivideDoubles(u64 dividendBits, u64 divisorBits)
{
    UnpackedDouble dividend;
    UnpackedDouble divisor;

    UnpackDouble(&dividendBits, &dividend);
    UnpackDouble(&divisorBits, &divisor);
    return PackDouble(Divide(&dividend, &divisor));
}

/* Negative, 0 or positive, as a is less than, equal to or greater than b; 1 when either is a NaN. */
s32 CompareUnpackedDoubles(UnpackedDouble* a, UnpackedDouble* b)
{
    if (IsNan(a)) {
        return 1;
    }
    if (IsNan(b)) {
        return 1;
    }
    if (IsInfinity(a)) {
        if (IsInfinity(b)) {
            return b->sign - a->sign;
        }
        return a->sign != 0 ? -1 : 1;
    }
    if (IsInfinity(b)) {
        return b->sign != 0 ? 1 : -1;
    }
    if (IsZero(a)) {
        if (IsZero(b)) {
            return 0;
        }
        return b->sign == 0 ? -1 : 1;
    }
    if (IsZero(b)) {
        return a->sign != 0 ? -1 : 1;
    }
    if (a->sign != b->sign) {
        return a->sign != 0 ? -1 : 1;
    }
    if (a->exponent > b->exponent) {
        return a->sign != 0 ? -1 : 1;
    }
    if (a->exponent < b->exponent) {
        return a->sign != 0 ? 1 : -1;
    }
    if (a->fraction.bits > b->fraction.bits) {
        return a->sign != 0 ? -1 : 1;
    }
    if (a->fraction.bits < b->fraction.bits) {
        return a->sign != 0 ? 1 : -1;
    }
    return 0;
}

s32 CompareDoubles(u64 aBits, u64 bBits)
{
    UnpackedDouble a;
    UnpackedDouble b;

    UnpackDouble(&aBits, &a);
    UnpackDouble(&bBits, &b);
    return CompareUnpackedDoubles(&a, &b);
}

u64 ConvertS32ToDouble(s32 value)
{
    UnpackedDouble parts;
    u64 fraction;
    s32 exponent;
    u64 shifted;

    parts.kind = FLOAT_CLASS_NUMBER;
    parts.sign = (u32)value >> 31;
    if (value == 0) {
        parts.kind = FLOAT_CLASS_ZERO;
    } else {
        parts.exponent = DOUBLE_POINT;
        if (parts.sign != 0) {
            if (value == (s32)0x80000000) {
                return DOUBLE_BITS_INT_MIN;
            }
            parts.fraction.bits = -value;
        } else {
            parts.fraction.bits = value;
        }
        fraction = parts.fraction.bits;
        if (fraction < DOUBLE_IMPLICIT_BIT) {
            exponent = parts.exponent;
            do {
                shifted = fraction << 1;
                exponent--;
                fraction = shifted;
            } while (shifted < DOUBLE_IMPLICIT_BIT);
            parts.exponent = exponent;
            parts.fraction.bits = fraction;
        }
    }
    return PackDouble(&parts);
}

static inline s32 SaturateToS32(s32 sign)
{
    return sign != 0 ? (s32)0x80000000 : 0x7FFFFFFF;
}

s32 ConvertDoubleToS32(u64 value)
{
    UnpackedDouble parts;
    s32 integer;

    UnpackDouble(&value, &parts);
    if (IsZero(&parts)) {
        return 0;
    }
    if (IsNan(&parts)) {
        return 0;
    }
    if (IsInfinity(&parts)) {
        return SaturateToS32(parts.sign);
    }
    if (parts.exponent < 0) {
        return 0;
    }
    if (parts.exponent >= 31) {
        return SaturateToS32(parts.sign);
    }
    integer = (s32)(parts.fraction.bits >> (DOUBLE_POINT - parts.exponent));
    if (parts.sign != 0) {
        integer = -integer;
    }
    return integer;
}

u32 ConvertDoubleToU32(u64 value)
{
    UnpackedDouble parts;
    s32 exponent;

    UnpackDouble(&value, &parts);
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
    exponent = parts.exponent;
    if (exponent > DOUBLE_POINT) {
        return (u32)(parts.fraction.bits << (exponent - DOUBLE_POINT));
    }
    return (u32)(parts.fraction.bits >> (DOUBLE_POINT - exponent));
}

/* PackDouble for the single precision, which has parts of its own. */
u64 PackDoubleFromParts(s32 kind, s32 sign, s32 exponent, u64 fraction)
{
    UnpackedDouble parts;

    parts.kind = kind;
    parts.sign = sign;
    parts.exponent = exponent;
    parts.fraction.bits = fraction;
    return PackDouble(&parts);
}

f32 ConvertDoubleToFloat(u64 bits)
{
    UnpackedDouble parts;
    s32 fraction;

    /* The lowest bit stays set when bits below it are lost, for the rounding. */
    UnpackDouble(&bits, &parts);
    fraction = (s32)(parts.fraction.bits >> DOUBLE_TO_FLOAT_SHIFT);
    if ((parts.fraction.bits & DOUBLE_TO_FLOAT_DROPPED) != 0) {
        fraction |= 1;
    }
    return PackFloatFromParts(parts.kind, parts.sign, parts.exponent, fraction);
}
