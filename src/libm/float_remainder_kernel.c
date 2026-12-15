/* SPDX-License-Identifier: CC0-1.0 */
/* The remainder of x / y for floats, with the sign of x (the kernel, unchecked). One of the math
 * library's files, built as C by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). */
#include "common.h"
#include "float_bits.h"
#include "functions/float_remainder_kernel.h"

static const f32 g_one = 1.0f;
static const f32 g_signedZeros[] = { 0.0f, -0.0f };

/* Unchecked remainder of x / y with the sign of x, computed exactly on the mantissas by shift and
 * subtract; NaN for y = 0, infinite x or NaN, x itself when |x| < |y|, a signed zero for an exact
 * multiple. */
f32 FloatRemainderKernel(f32 x, f32 y)
{
    s32 xBits, yBits, sign, xExp, yExp, diff, probe;
    u32 shift;
    f32 product;

    /* Signs off; the special cases first. */
    FLOAT_TO_BITS(xBits, x);
    FLOAT_TO_BITS(yBits, y);
    sign = xBits & FLOAT_SIGN_BIT;
    yBits &= FLOAT_ABS_MASK;
    xBits ^= sign;
    if (yBits == 0 || xBits > FLOAT_MAX_BITS || yBits > FLOAT_INFINITY_BITS) {
        product = x * y;
        return product / product;
    }
    if (xBits < yBits) return x;
    if (xBits == yBits) return g_signedZeros[(u32)sign >> 31];
    /* The binary exponents, counting the leading zeros of a denormal. */
    if (xBits < FLOAT_MIN_NORMAL_BITS) {
        xExp = FLOAT_MIN_EXPONENT;
        for (probe = xBits << 8; probe > 0; probe <<= 1) xExp -= 1;
    } else {
        xExp = (xBits >> FLOAT_MANTISSA_BITS) - FLOAT_EXPONENT_BIAS;
    }
    if (yBits < FLOAT_MIN_NORMAL_BITS) {
        yExp = FLOAT_MIN_EXPONENT;
        for (probe = yBits << 8; probe >= 0; probe <<= 1) yExp -= 1;
    } else {
        yExp = (yBits >> FLOAT_MANTISSA_BITS) - FLOAT_EXPONENT_BIAS;
    }
    /* The mantissas with their hidden bit (a denormal shifted up to the normal scale). */
    if (xExp >= FLOAT_MIN_EXPONENT) xBits = (xBits & FLOAT_MANTISSA_MASK) | FLOAT_MIN_NORMAL_BITS;
    else { shift = FLOAT_MIN_EXPONENT - xExp; xBits = xBits << shift; }
    if (yExp >= FLOAT_MIN_EXPONENT) yBits = (yBits & FLOAT_MANTISSA_MASK) | FLOAT_MIN_NORMAL_BITS;
    else { shift = FLOAT_MIN_EXPONENT - yExp; yBits = yBits << shift; }
    /* Long division, one exponent step at a time: subtract y where it fits and double. */
    shift = xExp - yExp;
    while (shift-- > 0) {
        diff = xBits - yBits;
        if (diff < 0) xBits = xBits + xBits;
        else {
            if (diff == 0) return g_signedZeros[(u32)sign >> 31];
            xBits = diff + diff;
        }
    }
    diff = xBits - yBits;
    if (diff >= 0) xBits = diff;
    /* Normalize the remainder and rebuild the float at y's exponent (a denormal when too small). */
    if (xBits == 0) return g_signedZeros[(u32)sign >> 31];
    while (xBits < FLOAT_MIN_NORMAL_BITS) {
        xBits = xBits + xBits;
        yExp -= 1;
    }
    if (yExp >= FLOAT_MIN_EXPONENT) {
        xBits = (xBits - FLOAT_MIN_NORMAL_BITS) | ((yExp + FLOAT_EXPONENT_BIAS) << FLOAT_MANTISSA_BITS);
        BITS_TO_FLOAT(x, xBits | sign);
    } else {
        shift = FLOAT_MIN_EXPONENT - yExp;
        xBits = xBits >> shift;
        BITS_TO_FLOAT(x, xBits | sign);
    }
    return x;
}
