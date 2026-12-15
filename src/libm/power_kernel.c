/* SPDX-License-Identifier: CC0-1.0 */
/* The power x ** y of floats (the kernel, unchecked). One of the math library's files, built as C
 * by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv, docs/TOOLCHAIN.md). */
#include "common.h"
#include "float_bits.h"
#include "functions/absolute_value.h"
#include "functions/power_kernel.h"
#include "functions/scale_by_power_of_two.h"
#include "functions/square_root_kernel.h"

/* The thresholds of PowerKernel, as float bits: the largest float below 2^24 (every float above
 * it is an even integer); 2^27, a y huge enough to overflow or underflow unless x is next to 1;
 * the bounds of "next to 1"; the mantissas of sqrt(3/2) and sqrt(3), which pick the base the
 * mantissa is reduced against; and 128 and 150, where 2 to the power overflows and underflows. */
#define POW_BELOW_EVEN_INTEGERS_BITS 0x4B7FFFFF
#define POW_HUGE_Y_BITS 0x4D000000
#define POW_NEAR_ONE_LOW_BITS 0x3F7FFFF8
#define POW_NEAR_ONE_HIGH_BITS 0x3F800007
#define POW_SQRT_3_OVER_2_MANTISSA 0x1CC471
#define POW_SQRT_3_MANTISSA 0x5DB3D7
#define POW_OVERFLOW_BITS 0x43000000           /* 128.0f */
#define POW_UNDERFLOW_BITS 0x43160000          /* 150.0f */
#define POW_NEGATIVE_UNDERFLOW_BITS 0xC3160000 /* -150.0f */

/* Long values are carried as a head and a tail: the head (cut to FLOAT_HIGH_HALF_MASK) has
 * exact products, the tail keeps the rest. */

static const f32 g_bases[] = { 1.0f, 1.5f };
static const f32 g_log2BaseHead[] = { 0.0f, 5.84960938e-01f };
static const f32 g_log2BaseTail[] = { 0.0f, 1.56322085e-06f };
static const f32 g_zero = 0.0f;
static const f32 g_one = 1.0f;
static const f32 g_two = 2.0f;
static const f32 g_subnormalScale = 16777216.0f;
static const f32 g_tenTo30 = 1.0e30f;
static const f32 g_tenToMinus30 = 1.0e-30f;
static const f32 g_logS4 = 6.0000002384e-01f;
static const f32 g_logS6 = 4.2857143283e-01f;
static const f32 g_logS8 = 3.3333334327e-01f;
static const f32 g_logS10 = 2.7272811532e-01f;
static const f32 g_logS12 = 2.3066075146e-01f;
static const f32 g_logS14 = 2.0697501302e-01f;
static const f32 g_expZ2 = 1.6666667163e-01f;
static const f32 g_expZ4 = -2.7777778450e-03f;
static const f32 g_expZ6 = 6.6137559770e-05f;
static const f32 g_expZ8 = -1.6533901999e-06f;
static const f32 g_expZ10 = 4.1381369442e-08f;
static const f32 g_ln2 = 6.9314718246e-01f;
static const f32 g_ln2Head = 6.93145752e-01f;
static const f32 g_ln2Tail = 1.42860654e-06f;
static const f32 g_overflowMargin = 4.2995665694e-08f;
static const f32 g_twoOver3Ln2 = 9.6179670095e-01f;
static const f32 g_twoOver3Ln2Head = 9.6179199219e-01f;
static const f32 g_twoOver3Ln2Tail = 4.7017383622e-06f;
static const f32 g_invLn2 = 1.4426950216e+00f;
static const f32 g_invLn2Head = 1.4426879883e+00f;
static const f32 g_invLn2Tail = 7.0526075433e-06f;

/* Unchecked x to the power y: handles the special arguments (zeros, infinities, NaNs, +-1,
 * negative base with an integer or odd y) first, then forms y times the logarithm of |x| in
 * extended precision and scales by a power of two; the sign follows an odd integer y. */
f32 PowerKernel(f32 x, f32 y)
{
    f32 value, absX, logHead, logTail, prodHead, prodTail;
    f32 yHead, log2Head, log2Tail, poly, factor, scratch, partA, partB, corr;
    f32 factor2, factorHead, factorTail, splitHead, splitTail;
    s32 mag, word, slot, yIntKind, n;
    s32 xBits, yBits, xMag, yMag, chopBits;

    FLOAT_TO_BITS(xBits, x);
    FLOAT_TO_BITS(yBits, y);
    xMag = xBits & FLOAT_ABS_MASK;
    yMag = yBits & FLOAT_ABS_MASK;

    /* y = 0 gives 1; a NaN gives NaN. */
    if (yMag == 0) {
        return g_one;
    }
    if (xMag > FLOAT_INFINITY_BITS || yMag > FLOAT_INFINITY_BITS) {
        return x + y;
    }

    /* For a negative x, what y is: 0 not an integer, 1 an odd integer, 2 an even integer. */
    yIntKind = 0;
    if (xBits < 0) {
        if (yMag > POW_BELOW_EVEN_INTEGERS_BITS) {
            yIntKind = 2;
        } else if (yMag > FLOAT_ONE_BITS - 1) {
            slot = (yMag >> FLOAT_MANTISSA_BITS) - FLOAT_EXPONENT_BIAS;
            word = yMag >> (FLOAT_MANTISSA_BITS - slot);
            if ((word << (FLOAT_MANTISSA_BITS - slot)) == yMag) {
                yIntKind = 2 - (word & 1);
            }
        }
    }

    /* y infinite, +-1, 2 and 0.5 have their own answers. */
    if (yMag == FLOAT_INFINITY_BITS) {
        if (xMag == FLOAT_ONE_BITS) {
            return y - y;
        } else if (xMag > FLOAT_ONE_BITS) {
            return (yBits >= 0) ? y : g_zero;
        } else {
            return (yBits < 0) ? -y : g_zero;
        }
    }
    if (yMag == FLOAT_ONE_BITS) {
        if (yBits < 0) {
            return g_one / x;
        }
        return x;
    }
    if (yBits == FLOAT_TWO_BITS) {
        return x * x;
    }
    if (yBits == FLOAT_HALF_BITS && xBits >= 0) {
        return SquareRootKernel(x);
    }

    /* x zero, infinite or +-1: |x| or its reciprocal, with the sign or NaN a negative x gives. */
    absX = AbsoluteValue(x);
    if (xMag == FLOAT_INFINITY_BITS || xMag == 0 || xMag == FLOAT_ONE_BITS) {
        value = absX;
        if (yBits < 0) {
            value = g_one / value;
        }
        if (xBits < 0) {
            if (((xMag - FLOAT_ONE_BITS) | yIntKind) == 0) {
                value = (value - value) / (value - value);
            } else if (yIntKind == 1) {
                value = -value;
            }
        }
        return value;
    }

    /* A negative x to a non-integer power is NaN. */
    if (((((u32)xBits >> 31) - 1) | yIntKind) == 0) {
        return (x - x) / (x - x);
    }

    /* Huge y: overflow or underflow at once unless x is next to 1, where log2(x) is a short
     * series in x - 1. */
    if (yMag > POW_HUGE_Y_BITS) {
        if (xMag < POW_NEAR_ONE_LOW_BITS) {
            return (yBits < 0) ? g_tenTo30 * g_tenTo30 : g_tenToMinus30 * g_tenToMinus30;
        }
        if (xMag > POW_NEAR_ONE_HIGH_BITS) {
            return (yBits > 0) ? g_tenTo30 * g_tenTo30 : g_tenToMinus30 * g_tenToMinus30;
        }
        scratch = x - g_one;
        corr = (scratch * scratch) * (0.5f - scratch * (0.333333343f - scratch * 0.25f));
        partA = g_invLn2Head * scratch;
        partB = scratch * g_invLn2Tail - corr * g_invLn2;
        log2Head = partA + partB;
        FLOAT_TO_BITS(chopBits, log2Head);
        chopBits &= FLOAT_HIGH_HALF_MASK;
        BITS_TO_FLOAT(log2Head, chopBits);
        log2Tail = partB - (log2Head - partA);
    } else {
        /* Otherwise log2(|x|) in two parts: the mantissa reduced near 1 or 1.5, then a series in
         * s = (m - b) / (m + b). */
        n = 0;
        if (xMag < FLOAT_MIN_NORMAL_BITS) {
            absX *= g_subnormalScale;
            n -= 24;
            FLOAT_TO_BITS(xMag, absX);
        }
        n += (xMag >> FLOAT_MANTISSA_BITS) - FLOAT_EXPONENT_BIAS;
        word = xMag & FLOAT_MANTISSA_MASK;
        xMag = word | FLOAT_ONE_BITS;
        if (word <= POW_SQRT_3_OVER_2_MANTISSA) {
            slot = 0;
        } else if (word < POW_SQRT_3_MANTISSA) {
            slot = 1;
        } else {
            slot = 0;
            n += 1;
            xMag -= FLOAT_MIN_NORMAL_BITS;
        }
        BITS_TO_FLOAT(absX, xMag);

        partA = absX - g_bases[slot];
        partB = g_one / (absX + g_bases[slot]);
        factor = partA * partB;
        factorHead = factor;
        FLOAT_TO_BITS(chopBits, factorHead);
        chopBits &= FLOAT_HIGH_HALF_MASK;
        BITS_TO_FLOAT(factorHead, chopBits);
        chopBits = ((xMag >> 1) | 0x20000000) + 0x40000 + (slot << 21);
        BITS_TO_FLOAT(splitHead, chopBits);
        splitTail = absX - (splitHead - g_bases[slot]);
        factorTail = partB * ((partA - factorHead * splitHead) - factorHead * splitTail);
        factor2 = factor * factor;
        poly = factor2 * factor2 * (g_logS4 + factor2 * (g_logS6 + factor2 * (g_logS8 + factor2 * (g_logS10 + factor2 * (g_logS12 + factor2 * g_logS14)))));
        poly += factorTail * (factorHead + factor);
        factor2 = factorHead * factorHead;
        splitHead = 3.0f + factor2 + poly;
        FLOAT_TO_BITS(chopBits, splitHead);
        chopBits &= FLOAT_HIGH_HALF_MASK;
        BITS_TO_FLOAT(splitHead, chopBits);
        splitTail = poly - ((splitHead - 3.0f) - factor2);
        partA = factorHead * splitHead;
        partB = factorTail * splitHead + splitTail * factor;
        prodHead = partA + partB;
        FLOAT_TO_BITS(chopBits, prodHead);
        chopBits &= FLOAT_HIGH_HALF_MASK;
        BITS_TO_FLOAT(prodHead, chopBits);
        prodTail = partB - (prodHead - partA);
        logHead = g_twoOver3Ln2Head * prodHead;
        logTail = g_twoOver3Ln2Tail * prodHead + prodTail * g_twoOver3Ln2 + g_log2BaseTail[slot];
        scratch = (f32)n;
        log2Head = ((logHead + logTail) + g_log2BaseHead[slot]) + scratch;
        FLOAT_TO_BITS(chopBits, log2Head);
        chopBits &= FLOAT_HIGH_HALF_MASK;
        BITS_TO_FLOAT(log2Head, chopBits);
        log2Tail = logTail - (((log2Head - scratch) - g_log2BaseHead[slot]) - logHead);
    }

    /* A negative x to an odd power keeps its sign. */
    factor = g_one;
    if (((((u32)xBits >> 31) - 1) | (yIntKind - 1)) == 0) {
        factor = -g_one;
    }

    /* y times log2(x), in two parts; overflow and underflow when it is out of a float's range. */
    FLOAT_TO_BITS(chopBits, y);
    chopBits &= FLOAT_HIGH_HALF_MASK;
    BITS_TO_FLOAT(yHead, chopBits);
    prodTail = (y - yHead) * log2Head + y * log2Tail;
    prodHead = yHead * log2Head;
    value = prodTail + prodHead;
    FLOAT_TO_BITS(word, value);
    /* 2^128 overflows, 2^-150 underflows. */
    if (word > POW_OVERFLOW_BITS) {
        return factor * g_tenTo30 * g_tenTo30;
    } else if (word == POW_OVERFLOW_BITS) {
        if (prodTail + g_overflowMargin > value - prodHead) {
            return factor * g_tenTo30 * g_tenTo30;
        }
    } else if ((word & FLOAT_ABS_MASK) > POW_UNDERFLOW_BITS) {
        return factor * g_tenToMinus30 * g_tenToMinus30;
    } else if ((u32)word == POW_NEGATIVE_UNDERFLOW_BITS) {
        if (prodTail <= value - prodHead) {
            return factor * g_tenToMinus30 * g_tenToMinus30;
        }
    }

    /* 2 to that power: its integer part n kept apart, the rest through a series for exp, then
     * scaled by 2^n. */
    mag = word & FLOAT_ABS_MASK;
    slot = (mag >> FLOAT_MANTISSA_BITS) - FLOAT_EXPONENT_BIAS;
    n = 0;
    if (mag > FLOAT_HALF_BITS) {
        n = word + (FLOAT_MIN_NORMAL_BITS >> (slot + 1));
        slot = ((n & FLOAT_ABS_MASK) >> FLOAT_MANTISSA_BITS) - FLOAT_EXPONENT_BIAS;
        BITS_TO_FLOAT(scratch, n & ~(FLOAT_MANTISSA_MASK >> slot));
        n = ((n & FLOAT_MANTISSA_MASK) | FLOAT_MIN_NORMAL_BITS) >> (FLOAT_MANTISSA_BITS - slot);
        if (word < 0) {
            n = -n;
        }
        prodHead -= scratch;
    }
    scratch = prodTail + prodHead;
    FLOAT_TO_BITS(chopBits, scratch);
    chopBits &= FLOAT_HIGH_HALF_MASK;
    BITS_TO_FLOAT(scratch, chopBits);
    partA = scratch * g_ln2Head;
    partB = (prodTail - (scratch - prodHead)) * g_ln2 + scratch * g_ln2Tail;
    value = partA + partB;
    corr = partB - (value - partA);
    scratch = value * value;
    log2Head = value - scratch * (g_expZ2 + scratch * (g_expZ4 + scratch * (g_expZ6 + scratch * (g_expZ8 + scratch * g_expZ10))));
    poly = (value * log2Head) / (log2Head - g_two) - (corr + value * corr);
    value = g_one - (poly - value);
    FLOAT_TO_BITS(word, value);
    word += n << FLOAT_MANTISSA_BITS;
    if ((word >> FLOAT_MANTISSA_BITS) <= 0) {
        value = ScaleByPowerOfTwo(value, n);
    } else {
        BITS_TO_FLOAT(value, word);
    }
    return factor * value;
}
