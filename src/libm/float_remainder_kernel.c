/* SPDX-License-Identifier: CC0-1.0 */
/* The remainder of x / y for floats, without the report of errors. */
#include "common.h"
#include "float_bits.h"
#include "functions/float_remainder_kernel.h"

static const f32 g_one = 1.0f;
static const f32 g_signedZeros[] = { 0.0f, -0.0f };

/* The remainder is exact and has the sign of x; NaN when y is zero or x infinite. */
f32 FloatRemainderKernel(f32 x, f32 y)
{
    s32 xBits, yBits, sign, xExp, yExp, diff, probe;
    u32 shift;
    f32 product;

    FLOAT_TO_BITS(xBits, x);
    FLOAT_TO_BITS(yBits, y);
    sign = xBits & FLOAT_SIGN_BIT;
    yBits &= FLOAT_ABS_MASK;
    xBits ^= sign;
    if (yBits == 0 || xBits > FLOAT_MAX_BITS || yBits > FLOAT_INFINITY_BITS) {
        product = x * y;
        return product / product;
    }
    if (xBits < yBits) {
        return x;
    }
    if (xBits == yBits) {
        return g_signedZeros[(u32)sign >> 31];
    }
    /* The exponents, a denormal's from its leading zeros. */
    if (xBits < FLOAT_MIN_NORMAL_BITS) {
        xExp = FLOAT_MIN_EXPONENT;
        for (probe = xBits << 8; probe > 0; probe <<= 1) {
            xExp--;
        }
    } else {
        xExp = (xBits >> FLOAT_MANTISSA_BITS) - FLOAT_EXPONENT_BIAS;
    }
    if (yBits < FLOAT_MIN_NORMAL_BITS) {
        yExp = FLOAT_MIN_EXPONENT;
        for (probe = yBits << 8; probe >= 0; probe <<= 1) {
            yExp--;
        }
    } else {
        yExp = (yBits >> FLOAT_MANTISSA_BITS) - FLOAT_EXPONENT_BIAS;
    }
    /* The mantissas with their implicit bit, a denormal's shifted up to it. */
    if (xExp >= FLOAT_MIN_EXPONENT) {
        xBits = (xBits & FLOAT_MANTISSA_MASK) | FLOAT_MIN_NORMAL_BITS;
    } else {
        shift = FLOAT_MIN_EXPONENT - xExp;
        xBits <<= shift;
    }
    if (yExp >= FLOAT_MIN_EXPONENT) {
        yBits = (yBits & FLOAT_MANTISSA_MASK) | FLOAT_MIN_NORMAL_BITS;
    } else {
        shift = FLOAT_MIN_EXPONENT - yExp;
        yBits <<= shift;
    }
    /* Long division, one bit at a time. */
    shift = xExp - yExp;
    while (shift-- > 0) {
        diff = xBits - yBits;
        if (diff < 0) {
            xBits <<= 1;
        } else {
            if (diff == 0) {
                return g_signedZeros[(u32)sign >> 31];
            }
            xBits = diff << 1;
        }
    }
    diff = xBits - yBits;
    if (diff >= 0) {
        xBits = diff;
    }
    if (xBits == 0) {
        return g_signedZeros[(u32)sign >> 31];
    }
    /* The remainder as a float, a denormal when it is too small. */
    while (xBits < FLOAT_MIN_NORMAL_BITS) {
        xBits <<= 1;
        yExp--;
    }
    if (yExp >= FLOAT_MIN_EXPONENT) {
        xBits = (xBits - FLOAT_MIN_NORMAL_BITS) | ((yExp + FLOAT_EXPONENT_BIAS) << FLOAT_MANTISSA_BITS);
        BITS_TO_FLOAT(x, xBits | sign);
    } else {
        shift = FLOAT_MIN_EXPONENT - yExp;
        xBits >>= shift;
        BITS_TO_FLOAT(x, xBits | sign);
    }
    return x;
}
