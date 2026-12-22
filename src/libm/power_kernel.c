/* SPDX-License-Identifier: CC0-1.0 */
/* The power x ** y of floats, without the report of errors. */
#include "common.h"
#include "float_bits.h"
#include "functions/absolute_value.h"
#include "functions/power_kernel.h"
#include "functions/scale_by_power_of_two.h"
#include "functions/square_root_kernel.h"

/* Floats, as bits. */
#define POW_BELOW_EVEN_INTEGERS_BITS 0x4B7FFFFF /* every larger float is an even integer */
#define POW_HUGE_Y_BITS 0x4D000000              /* 2^27: a larger y overflows or underflows, but for an x near 1 */
#define POW_NEAR_ONE_LOW_BITS 0x3F7FFFF8
#define POW_NEAR_ONE_HIGH_BITS 0x3F800007
#define POW_SQRT_3_OVER_2_MANTISSA 0x1CC471     /* the mantissa of sqrt(3/2) */
#define POW_SQRT_3_MANTISSA 0x5DB3D7            /* the mantissa of sqrt(3) */
#define POW_OVERFLOW_BITS 0x43000000            /* 128: 2 to that power overflows */
#define POW_UNDERFLOW_BITS 0x43160000           /* 150 */
#define POW_NEGATIVE_UNDERFLOW_BITS 0xC3160000  /* -150: 2 to that power underflows */

/* Whether y is an integer. */
#define POW_Y_FRACTIONAL 0
#define POW_Y_ODD 1
#define POW_Y_EVEN 2

/* Many values are in two parts: the head has only the higher half of a mantissa, so that its products are
 * exact, and the tail is the rest. */

/* The numbers a mantissa is compared to, and their base-2 logarithms. */
static const f32 g_bases[] = { 1.0f, 1.5f };
static const f32 g_log2BaseHead[] = { 0.0f, 5.84960938e-01f };
static const f32 g_log2BaseTail[] = { 0.0f, 1.56322085e-06f };
static const f32 g_zero = 0.0f;
static const f32 g_one = 1.0f;
static const f32 g_two = 2.0f;
static const f32 g_subnormalScale = 16777216.0f;    /* 2^24 */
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
static const f32 g_overflowMargin = 4.2995665694e-08f;  /* from 128 to the logarithm of the largest float */
static const f32 g_twoOver3Ln2 = 9.6179670095e-01f;
static const f32 g_twoOver3Ln2Head = 9.6179199219e-01f;
static const f32 g_twoOver3Ln2Tail = 4.7017383622e-06f;
static const f32 g_invLn2 = 1.4426950216e+00f;
static const f32 g_invLn2Head = 1.4426879883e+00f;
static const f32 g_invLn2Tail = 7.0526075433e-06f;

/* y times the base-2 logarithm of |x|, in more precision than a float has, and then 2 to that power. */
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

    if (yMag == 0) {
        return g_one;
    }
    if (xMag > FLOAT_INFINITY_BITS || yMag > FLOAT_INFINITY_BITS) {
        return x + y;
    }

    /* What y is matters to a negative x. */
    yIntKind = POW_Y_FRACTIONAL;
    if (xBits < 0) {
        if (yMag > POW_BELOW_EVEN_INTEGERS_BITS) {
            yIntKind = POW_Y_EVEN;
        } else if (yMag > FLOAT_ONE_BITS - 1) {
            slot = (yMag >> FLOAT_MANTISSA_BITS) - FLOAT_EXPONENT_BIAS;
            word = yMag >> (FLOAT_MANTISSA_BITS - slot);
            if ((word << (FLOAT_MANTISSA_BITS - slot)) == yMag) {
                yIntKind = POW_Y_EVEN - (word & 1);
            }
        }
    }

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

    absX = AbsoluteValue(x);
    /* x is zero, infinite, 1 or -1. */
    if (xMag == FLOAT_INFINITY_BITS || xMag == 0 || xMag == FLOAT_ONE_BITS) {
        value = absX;
        if (yBits < 0) {
            value = g_one / value;
        }
        if (xBits < 0) {
            if (((xMag - FLOAT_ONE_BITS) | yIntKind) == 0) {
                value = (value - value) / (value - value);
            } else if (yIntKind == POW_Y_ODD) {
                value = -value;
            }
        }
        return value;
    }

    /* A negative x to a fractional power is a NaN. */
    if (((((u32)xBits >> 31) - 1) | yIntKind) == 0) {
        return (x - x) / (x - x);
    }

    if (yMag > POW_HUGE_Y_BITS) {
        if (xMag < POW_NEAR_ONE_LOW_BITS) {
            return (yBits < 0) ? g_tenTo30 * g_tenTo30 : g_tenToMinus30 * g_tenToMinus30;
        }
        if (xMag > POW_NEAR_ONE_HIGH_BITS) {
            return (yBits > 0) ? g_tenTo30 * g_tenTo30 : g_tenToMinus30 * g_tenToMinus30;
        }
        /* Near 1, log2(x) is a short series in x - 1. */
        scratch = x - g_one;
        corr = (scratch * scratch) * (0.5f - scratch * (0.333333343f - scratch * 0.25f));
        partA = g_invLn2Head * scratch;
        partB = scratch * g_invLn2Tail - corr * g_invLn2;
        log2Head = partA + partB;
        FLOAT_HEAD(log2Head, log2Head, chopBits);
        log2Tail = partB - (log2Head - partA);
    } else {
        /* |x| is 2^n times absX, near 1 or 1.5; its log2 is a series in
         * factor = (absX - base) / (absX + base). */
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
            n++;
            xMag -= FLOAT_MIN_NORMAL_BITS;
        }
        BITS_TO_FLOAT(absX, xMag);

        partA = absX - g_bases[slot];
        partB = g_one / (absX + g_bases[slot]);
        factor = partA * partB;
        factorHead = factor;
        FLOAT_HEAD(factorHead, factorHead, chopBits);
        chopBits = ((xMag >> 1) | 0x20000000) + 0x40000 + (slot << 21);
        BITS_TO_FLOAT(splitHead, chopBits);
        splitTail = absX - (splitHead - g_bases[slot]);
        factorTail = partB * ((partA - factorHead * splitHead) - factorHead * splitTail);
        factor2 = factor * factor;
        poly = factor2 * factor2
               * (g_logS4 + factor2 * (g_logS6 + factor2 * (g_logS8 + factor2 * (g_logS10
                                                            + factor2 * (g_logS12 + factor2 * g_logS14)))));
        poly += factorTail * (factorHead + factor);
        factor2 = factorHead * factorHead;
        splitHead = 3.0f + factor2 + poly;
        FLOAT_HEAD(splitHead, splitHead, chopBits);
        splitTail = poly - ((splitHead - 3.0f) - factor2);
        partA = factorHead * splitHead;
        partB = factorTail * splitHead + splitTail * factor;
        prodHead = partA + partB;
        FLOAT_HEAD(prodHead, prodHead, chopBits);
        prodTail = partB - (prodHead - partA);
        logHead = g_twoOver3Ln2Head * prodHead;
        logTail = g_twoOver3Ln2Tail * prodHead + prodTail * g_twoOver3Ln2 + g_log2BaseTail[slot];
        scratch = (f32)n;
        log2Head = ((logHead + logTail) + g_log2BaseHead[slot]) + scratch;
        FLOAT_HEAD(log2Head, log2Head, chopBits);
        log2Tail = logTail - (((log2Head - scratch) - g_log2BaseHead[slot]) - logHead);
    }

    /* From here on `factor` is the sign, negative for a negative x to an odd power. */
    factor = g_one;
    if (((((u32)xBits >> 31) - 1) | (yIntKind - POW_Y_ODD)) == 0) {
        factor = -g_one;
    }

    /* y times log2(|x|), in two parts. */
    FLOAT_HEAD(yHead, y, chopBits);
    prodTail = (y - yHead) * log2Head + y * log2Tail;
    prodHead = yHead * log2Head;
    value = prodTail + prodHead;
    FLOAT_TO_BITS(word, value);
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

    /* 2 to that power: a series for the fraction, times 2 to the integer part, n. */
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
    FLOAT_HEAD(scratch, scratch, chopBits);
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
