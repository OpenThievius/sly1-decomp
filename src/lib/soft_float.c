/* SPDX-License-Identifier: CC0-1.0 */
/* The toolchain runtime's software floating point, double precision: the whole object,
 * 0x1FC910-0x1FD5D0 (pack, add, subtract, compare, multiply, divide, and the conversions to and
 * from integers and single precision). A double travels as its 64 bits. C, built by cc1
 * (config/cflags.tsv), as the runtime was compiled (docs/TOOLCHAIN.md). Written for this project
 * from retail's code. FLUSH_TINY is the runtime's build switch that reads denormals as zero: the
 * code it disables leaves its loop's alignment in retail. */
#include "common.h"

/* What a double taken apart holds, in libgcc fp-bit's order (as soft_float_single.c's FloatClass). */
enum DoubleClass {
    DOUBLE_CLASS_SNAN = 0,     /* signalling NaN */
    DOUBLE_CLASS_QNAN = 1,     /* quiet NaN */
    DOUBLE_CLASS_ZERO = 2,     /* zero (denormals are read as zero) */
    DOUBLE_CLASS_NUMBER = 3,   /* finite, non-zero */
    DOUBLE_CLASS_INFINITY = 4
};

#define DOUBLE_EXP_BIAS 0x3FF       /* the exponent field's bias */
#define DOUBLE_EXP_ALL_ONES 0x7FF   /* the exponent field of infinity and NaN */
#define DOUBLE_EXP_MIN (-0x3FE)     /* the smallest normal unbiased exponent */
#define DOUBLE_EXP_LIMIT 0x400      /* unbiased exponents from here on overflow to infinity */
#define DOUBLE_FRAC_BITS 52         /* the stored fraction bits */
#define DOUBLE_FRAC_MASK 0x000FFFFFFFFFFFFFull
#define DOUBLE_QUIET_NAN_BIT 0x0008000000000000ull /* the top stored fraction bit: set in a quiet NaN */
#define DOUBLE_GUARD_BITS 8         /* a taken-apart fraction carries 8 rounding bits below the stored ones */
#define DOUBLE_GUARD_MASK 0xFF
#define DOUBLE_GUARD_HALF 0x80      /* exactly half a unit in the last place */
#define DOUBLE_POINT 60             /* the implicit one's bit in a taken-apart fraction (the binary point) */
#define DOUBLE_IMPLICIT_BIT 0x1000000000000000ull
#define DOUBLE_CARRY_BIT 0x2000000000000000ull /* a sum or rounding carried past the implicit one */
#define DOUBLE_DENORMAL_SHIFT_LIMIT 56 /* a denormal shifted further than this keeps no bits */
#define DOUBLE_BITS_INT_MIN 0xC1E0000000000000ULL /* -2^31, the one s32 whose magnitude does not fit */

/* A double taken apart: its class (DoubleClass), sign, unbiased exponent and fraction (the
 * implicit one at bit DOUBLE_POINT, DOUBLE_GUARD_BITS rounding bits at the bottom). */
typedef struct Unpacked {
    u32 kind;
    s32 sign;
    s32 exponent;
    s32 pad;
    union {
        u64 ll;
        u32 l[2];
    } fraction;
} Unpacked;

#define IS_NAN(p) ((p)->kind < DOUBLE_CLASS_ZERO)
#define IS_ZERO(p) (((p)->kind ^ DOUBLE_CLASS_ZERO) == 0)
#define IS_INF(p) (((p)->kind ^ DOUBLE_CLASS_INFINITY) == 0)

u64 MultiplySigned64(s64 u, s64 v);
f32 PackFloatFromParts(s32 kind, s32 sign, s32 exponent, s32 fraction);

/* The NaN that an invalid operation returns. */
static Unpacked g_invalidOperationNan;

/* Tiny values read as zero. */
#define FLUSH_TINY 1

/* Packs a double taken apart (kind, sign, exponent, fraction) back into its 64 bits, rounding and
 * handling NaN, zero, infinity and denormals. */
u64 PackDouble(Unpacked* parts)
{
    union {
        u64 u;
        struct {
            u64 mant : 52;
            u64 expo : 11;
            u64 sign : 1;
        } b;
    } bits;
    u64 mant = parts->fraction.ll;
    s32 expo = 0;
    u32 sign = parts->sign;

    if (IS_NAN(parts)) {
        expo = DOUBLE_EXP_ALL_ONES;
        mant = mant | DOUBLE_QUIET_NAN_BIT;
    } else if (IS_INF(parts)) {
        expo = DOUBLE_EXP_ALL_ONES;
        mant = 0;
    } else if (IS_ZERO(parts)) {
        mant = 0;
    } else if (mant != 0) {
        /* Below the smallest exponent: shifted into a denormal (or nothing); above the largest:
         * infinity; otherwise biased and rounded to nearest even on the 8 guard bits. */
        s32 exponent = parts->exponent;
        if (exponent < DOUBLE_EXP_MIN) {
            s32 shift = DOUBLE_EXP_MIN - exponent;
            if (shift > DOUBLE_DENORMAL_SHIFT_LIMIT) {
                mant = 0;
            } else {
                mant = mant >> shift;
            }
            mant = mant >> DOUBLE_GUARD_BITS;
        } else if (exponent >= DOUBLE_EXP_LIMIT) {
            expo = DOUBLE_EXP_ALL_ONES;
            mant = 0;
        } else {
            expo = exponent + DOUBLE_EXP_BIAS;
            /* A tie rounds up only from an odd last bit; anything else adds just under half. */
            if ((mant & DOUBLE_GUARD_MASK) == DOUBLE_GUARD_HALF) {
                if ((mant & (DOUBLE_GUARD_MASK + 1)) != 0) {
                    mant = mant + DOUBLE_GUARD_HALF;
                }
            } else {
                mant = mant + (DOUBLE_GUARD_HALF - 1);
            }
            if (mant >= DOUBLE_CARRY_BIT) {
                mant = mant >> 1;
                expo = expo + 1;
            }
            mant = mant >> DOUBLE_GUARD_BITS;
        }
    }

    bits.b.mant = mant;
    bits.b.expo = expo;
    bits.b.sign = sign;
    return bits.u;
}

/* Takes a double's 64 bits apart into kind, sign, unbiased exponent and fraction (every operation
 * of soft_float.c starts with it). */
void UnpackDouble(u64* in, Unpacked* out)
{
    u64 bits = *in;
    u64 fraction = bits & DOUBLE_FRAC_MASK;
    s32 exponent = (s32)(bits >> DOUBLE_FRAC_BITS) & DOUBLE_EXP_ALL_ONES;

    out->sign = (s32)(bits >> 63);
    /* Exponent 0: zero (denormals too, with FLUSH_TINY); all ones: infinity or a NaN (quiet
     * when the top fraction bit is set); otherwise the implicit bit and 8 guard bits added. */
    if (exponent == 0) {
        if (FLUSH_TINY || fraction == 0) {
            out->kind = DOUBLE_CLASS_ZERO;
        } else {
            out->kind = DOUBLE_CLASS_NUMBER;
            exponent -= -DOUBLE_EXP_MIN;
            fraction <<= DOUBLE_GUARD_BITS;
            while (fraction < DOUBLE_IMPLICIT_BIT) {
                fraction <<= 1;
                exponent--;
            }
            out->exponent = exponent;
            out->fraction.ll = fraction;
        }
    } else if (exponent == DOUBLE_EXP_ALL_ONES) {
        if (fraction == 0) {
            out->kind = DOUBLE_CLASS_INFINITY;
        } else {
            if (fraction & DOUBLE_QUIET_NAN_BIT)
                out->kind = DOUBLE_CLASS_QNAN;
            else
                out->kind = DOUBLE_CLASS_SNAN;
            out->fraction.ll = fraction;
        }
    } else {
        out->exponent = exponent - DOUBLE_EXP_BIAS;
        out->kind = DOUBLE_CLASS_NUMBER;
        out->fraction.ll = (fraction << DOUBLE_GUARD_BITS) | DOUBLE_IMPLICIT_BIT;
    }
}

/* Adds two unpacked doubles, aligning their exponents and handling the special kinds (the double
 * add and subtract call it). */
Unpacked* AddUnpackedDoubles(Unpacked* a, Unpacked* b, Unpacked* result)
{
    s32 aExponent, bExponent;
    u64 aFraction, bFraction;
    s64 difference;
    s32 exponentGap;

    /* NaNs pass through; infinities of opposite signs make the invalid NaN; zeros add to the
     * other operand (two zeros keep a negative sign only when both are). */
    if (IS_NAN(a)) return a;
    if (IS_NAN(b)) return b;
    if (IS_INF(a)) {
        if (IS_INF(b) && a->sign != b->sign) return &g_invalidOperationNan;
        return a;
    }
    if (IS_INF(b)) return b;
    if (IS_ZERO(b)) {
        if (IS_ZERO(a)) {
            *result = *a;
            result->sign = a->sign & b->sign;
            return result;
        }
        return a;
    }
    if (IS_ZERO(a)) return b;

    /* Align the smaller exponent to the larger, keeping a sticky low bit. */
    aExponent = a->exponent;
    bExponent = b->exponent;
    aFraction = a->fraction.ll;
    bFraction = b->fraction.ll;
    exponentGap = aExponent - bExponent;
    if (exponentGap < 0) exponentGap = -exponentGap;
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
        /* Too far apart: the smaller operand vanishes. */
        if (aExponent > bExponent) {
            bFraction = 0;
        } else {
            aExponent = bExponent;
            aFraction = 0;
        }
    }
    /* Opposite signs subtract (the result normalised back up); the same signs add. */
    if (a->sign != b->sign) {
        if (a->sign) difference = -aFraction + bFraction;
        else difference = aFraction - bFraction;
        if (difference >= 0) {
            result->sign = 0;
            result->exponent = aExponent;
            result->fraction.ll = difference;
        } else {
            result->sign = 1;
            result->exponent = aExponent;
            result->fraction.ll = -difference;
        }
        while (result->fraction.ll < DOUBLE_IMPLICIT_BIT && result->fraction.ll) {
            result->fraction.ll <<= 1;
            result->exponent--;
        }
    } else {
        result->sign = a->sign;
        result->exponent = aExponent;
        result->fraction.ll = aFraction + bFraction;
    }
    result->kind = DOUBLE_CLASS_NUMBER;
    /* A carry past the implicit one: shift down once, keeping the sticky bit. */
    if (result->fraction.ll >= DOUBLE_CARRY_BIT) {
        result->fraction.ll = (result->fraction.ll & 1) | (result->fraction.ll >> 1);
        result->exponent++;
    }
    return result;
}

/* Unpacks two doubles, adds them with AddUnpackedDoubles and packs the sum; the compiler calls it
 * for a double add. */
u64 AddDoubles(u64 aBits, u64 bBits)
{
    Unpacked a;
    Unpacked b;
    Unpacked sum;

    UnpackDouble(&aBits, &a);
    UnpackDouble(&bBits, &b);
    return PackDouble(AddUnpackedDoubles(&a, &b, &sum));
}

/* Flips the sign of the second unpacked double, adds with AddUnpackedDoubles and packs the
 * result; the compiler calls it for a double subtract. */
u64 SubtractDoubles(u64 aBits, u64 bBits)
{
    Unpacked a;
    Unpacked b;
    Unpacked difference;

    UnpackDouble(&aBits, &a);
    UnpackDouble(&bBits, &b);
    b.sign ^= 1;
    return PackDouble(AddUnpackedDoubles(&a, &b, &difference));
}

/* Multiplies two unpacked doubles (the soft-float multiply core): NaN and infinity/zero cases
 * first (infinity times zero gives the NaN record g_invalidOperationNan), then the 64-bit fractions through
 * four 32-bit partial products, the exponents added and the result renormalised and rounded to
 * nearest even. */
static inline Unpacked* Multiply(Unpacked* a, Unpacked* b, Unpacked* result)
{
    u64 high;
    u64 low;
    u64 aLow, aHigh, bLow, bHigh;
    u64 prodLoLo, prodHiLo, prodLoHi, prodHiHi;
    u64 middle, sumHigh, sumLow;

    /* The special kinds: a NaN passes through, infinity times zero is invalid, an infinity or a
     * zero gives itself; each with the product's sign. */
    if (IS_NAN(a)) {
        a->sign = a->sign != b->sign;
        return a;
    }
    if (IS_NAN(b)) {
        b->sign = a->sign != b->sign;
        return b;
    }
    if (IS_INF(a)) {
        if (IS_ZERO(b)) {
            return &g_invalidOperationNan;
        }
        a->sign = a->sign != b->sign;
        return a;
    }
    if (IS_INF(b)) {
        if (IS_ZERO(a)) {
            return &g_invalidOperationNan;
        }
        b->sign = a->sign != b->sign;
        return b;
    }
    if (IS_ZERO(a)) {
        a->sign = a->sign != b->sign;
        return a;
    }
    if (IS_ZERO(b)) {
        b->sign = a->sign != b->sign;
        return b;
    }
    /* The 128-bit product of the two fractions from four 32-bit products. */
    aLow = a->fraction.ll & 0xFFFFFFFF;
    aHigh = a->fraction.ll >> 32;
    bLow = b->fraction.ll & 0xFFFFFFFF;
    bHigh = b->fraction.ll >> 32;
    prodLoLo = MultiplySigned64(bLow, aLow);
    prodHiLo = MultiplySigned64(bHigh, aLow);
    prodLoHi = MultiplySigned64(bLow, aHigh);
    prodHiHi = MultiplySigned64(bHigh, aHigh);
    /* The two middle products overlap the halves; each carry goes up. */
    middle = prodHiLo + prodLoHi;
    sumHigh = 0;
    if (middle < prodHiLo) {
        sumHigh += (u64)1 << 32;
    }
    sumLow = prodLoLo + (middle << 32);
    if (sumLow < prodLoLo) {
        sumHigh++;
    }
    sumHigh += ((middle >> 32) & 0xFFFFFFFF) + prodHiHi;
    high = sumHigh;
    low = sumLow;
    /* Normalise the high half (the low half's bits shifted in and out), then round to nearest
     * even on the 8 guard bits, the low half breaking a tie. */
    result->exponent = a->exponent + b->exponent;
    result->sign = a->sign != b->sign;
    /* The product of two fractions with their point at bit 60 has it at bit 120, bit 56 of the
     * high half: 4 more in the exponent puts it back at DOUBLE_POINT. */
    result->exponent += 4;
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
    result->fraction.ll = high;
    result->kind = DOUBLE_CLASS_NUMBER;
    return result;
}

/* Unpacks two doubles, multiplies the fractions through four 32-bit products, adds the exponents
 * and packs the result. */
u64 MultiplyDoubles(u64 aBits, u64 bBits)
{
    Unpacked a;
    Unpacked b;
    Unpacked product;

    UnpackDouble(&aBits, &a);
    UnpackDouble(&bBits, &b);
    return PackDouble(Multiply(&a, &b, &product));
}

/* Divides one unpacked double by another (the soft-float divide core): NaN, infinity and zero
 * cases first (a zero or infinite pair gives the NaN record g_invalidOperationNan; a zero divisor gives kind
 * 4, infinity), then a restoring division of the fractions bit by bit with the exponents
 * subtracted, rounded to nearest even. */
static inline Unpacked* Divide(Unpacked* a, Unpacked* b)
{
    u64 remainder;
    u64 divisor;
    u64 quotientBit;
    u64 quotient;

    /* The special kinds: NaN passes through; infinity over infinity and zero over zero are
     * invalid; over infinity gives zero, over zero infinity. */
    if (IS_NAN(a)) {
        return a;
    }
    if (IS_NAN(b)) {
        return b;
    }
    a->sign ^= b->sign;
    if (IS_INF(a) || IS_ZERO(a)) {
        if (a->kind == b->kind) {
            return &g_invalidOperationNan;
        }
        return a;
    }
    if (IS_INF(b)) {
        a->fraction.ll = 0;
        a->exponent = 0;
        return a;
    }
    if (IS_ZERO(b)) {
        a->kind = DOUBLE_CLASS_INFINITY;
        return a;
    }
    /* Restoring division, one quotient bit a step, then rounding as for the product. */
    a->exponent = a->exponent - b->exponent;
    remainder = a->fraction.ll;
    divisor = b->fraction.ll;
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
    a->fraction.ll = quotient;
    return a;
}

/* Unpacks two doubles, divides them and packs the result (FormatExponent calls it). */
u64 DivideDoubles(u64 dividendBits, u64 divisorBits)
{
    Unpacked dividend;
    Unpacked divisor;

    UnpackDouble(&dividendBits, &dividend);
    UnpackDouble(&divisorBits, &divisor);
    return PackDouble(Divide(&dividend, &divisor));
}

/* Compares two unpacked doubles by kind, sign, exponent and fraction (the double comparison calls
 * it). */
s32 CompareUnpackedDoubles(Unpacked* a, Unpacked* b)
{
    /* A NaN is unordered (1); then infinities, zeros, the signs, the exponents and the fractions
     * decide, the order turned round for negative values. */
    if (IS_NAN(a)) {
        return 1;
    }
    if (IS_NAN(b)) {
        return 1;
    }
    if (IS_INF(a)) {
        if (IS_INF(b)) {
            return b->sign - a->sign;
        }
        return a->sign != 0 ? -1 : 1;
    }
    if (IS_INF(b)) {
        return b->sign != 0 ? 1 : -1;
    }
    if (IS_ZERO(a)) {
        if (IS_ZERO(b)) {
            return 0;
        }
        return b->sign == 0 ? -1 : 1;
    }
    if (IS_ZERO(b)) {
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
    if (a->fraction.ll > b->fraction.ll) {
        return a->sign != 0 ? -1 : 1;
    }
    if (a->fraction.ll < b->fraction.ll) {
        return a->sign != 0 ? 1 : -1;
    }
    return 0;
}

/* Unpacks two doubles and returns the order CompareUnpackedDoubles finds; the compiler calls it
 * for a double comparison. */
s32 CompareDoubles(u64 aBits, u64 bBits)
{
    Unpacked a;
    Unpacked b;

    UnpackDouble(&aBits, &a);
    UnpackDouble(&bBits, &b);
    return CompareUnpackedDoubles(&a, &b);
}

/* Builds a double from a signed 32-bit integer: sign, normalised magnitude and exponent, then
 * PackDouble. */
u64 ConvertS32ToDouble(s32 value)
{
    Unpacked parts;
    u64 fraction;
    s32 exponent;
    u64 shifted;

    parts.kind = DOUBLE_CLASS_NUMBER;
    parts.sign = (u32)value >> 31;
    if (value == 0) {
        parts.kind = DOUBLE_CLASS_ZERO;
    } else {
        /* The integer sits at the binary point's units: exponent DOUBLE_POINT. */
        parts.exponent = DOUBLE_POINT;
        if (parts.sign != 0) {
            if (value == (s32)0x80000000) {
                return DOUBLE_BITS_INT_MIN;
            }
            parts.fraction.ll = (s32)-value;
        } else {
            parts.fraction.ll = value;
        }
        /* Normalise the magnitude to the fraction's top bit. */
        fraction = parts.fraction.ll;
        if (fraction < DOUBLE_IMPLICIT_BIT) {
            exponent = parts.exponent;
            do {
                shifted = fraction << 1;
                exponent--;
                fraction = shifted;
            } while (shifted < DOUBLE_IMPLICIT_BIT);
            parts.exponent = exponent;
            parts.fraction.ll = fraction;
        }
    }
    return PackDouble(&parts);
}

/* The s32 limit of a sign, for a value too large to convert. */
static inline s32 SaturateToS32(s32 sign)
{
    return (sign != 0) ? (s32)0x80000000 : 0x7FFFFFFF;
}

/* Converts a double to a signed 32-bit integer, 0 for NaN and zero, saturating at the limits. */
s32 ConvertDoubleToS32(u64 value)
{
    Unpacked parts;
    s32 integer;

    UnpackDouble(&value, &parts);
    if (IS_ZERO(&parts)) {
        return 0;
    }
    if (IS_NAN(&parts)) {
        return 0;
    }
    /* Infinity and anything from 2^31 up give the limit of the sign; below one truncates to 0. */
    if (IS_INF(&parts)) {
        return SaturateToS32(parts.sign);
    }
    if (parts.exponent < 0) {
        return 0;
    }
    if (parts.exponent >= 31) {
        return SaturateToS32(parts.sign);
    }
    integer = (s32)(parts.fraction.ll >> (DOUBLE_POINT - parts.exponent));
    if (parts.sign != 0) {
        integer = -integer;
    }
    return integer;
}

/* Converts a double to an unsigned 32-bit integer, 0 for negative values and NaN, 0xFFFFFFFF
 * above the range. */
u32 ConvertDoubleToU32(u64 value)
{
    Unpacked parts;
    s32 exponent;

    UnpackDouble(&value, &parts);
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
        return 0xFFFFFFFF;
    }
    if (parts.exponent < 0) {
        return 0;
    }
    if (parts.exponent >= 32) {
        return 0xFFFFFFFF;
    }
    /* The fraction shifted so the binary point lands at bit 0 (the left shift, for exponents past
     * DOUBLE_POINT, cannot happen after the test above but is in retail's code). */
    exponent = parts.exponent;
    if (exponent > DOUBLE_POINT) {
        return (u32)(parts.fraction.ll << (exponent - DOUBLE_POINT));
    }
    return (u32)(parts.fraction.ll >> (DOUBLE_POINT - exponent));
}

/* Packs a double from a kind, sign, exponent and fraction passed as loose arguments (fptodp,
 * ConvertFloatToDouble, calls it). */
u64 PackDoubleFromParts(s32 kind, s32 sign, s32 exponent, u64 fraction)
{
    Unpacked args;

    args.kind = kind;
    args.sign = sign;
    args.exponent = exponent;
    args.fraction.ll = fraction;
    return PackDouble(&args);
}

/* Unpacks a double, narrows its fraction to 32 bits with a sticky low bit and packs it as a float
 * with PackFloatFromParts. */
f32 ConvertDoubleToFloat(u64 bits)
{
    Unpacked parts;
    s32 fraction;

    /* Dropping 30 bits moves the binary point from bit 60 to the single's bit 30; any bit
     * dropped sets the sticky bit. */
    UnpackDouble(&bits, &parts);
    fraction = (s32)(parts.fraction.ll >> 30);
    if ((parts.fraction.ll & 0x3FFFFFFFULL) != 0) fraction |= 1;
    return PackFloatFromParts(parts.kind, parts.sign, parts.exponent, fraction);
}
