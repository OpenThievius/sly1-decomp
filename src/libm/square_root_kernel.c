/* SPDX-License-Identifier: CC0-1.0 */
/* The square root of a float, without the report of errors. */
#include "common.h"
#include "float_bits.h"
#include "functions/square_root_kernel.h"

static const f32 g_one = 1.0f;
static const f32 g_tenToMinus30 = 1.0e-30f;

/* Computed a bit at a time, and rounded to the nearest; NaN below zero. */
f32 SquareRootKernel(f32 x)
{
    s32 bits, exponent, shift, twiceRoot, root, trial, bit;
    f32 result;

    FLOAT_TO_BITS(bits, x);
    if ((bits & FLOAT_INFINITY_BITS) == FLOAT_INFINITY_BITS) {
        return x * x + x;
    }
    if (bits <= 0) {
        if ((bits & FLOAT_ABS_MASK) == 0) {
            return x;
        }
        if (bits < 0) {
            return (x - x) / (x - x);
        }
    }
    exponent = bits >> FLOAT_MANTISSA_BITS;
    if (exponent == 0) {
        for (shift = 0; (bits & FLOAT_MIN_NORMAL_BITS) == 0; shift++) {
            bits <<= 1;
        }
        exponent -= shift - 1;
    }
    exponent -= FLOAT_EXPONENT_BIAS;
    bits = (bits & FLOAT_MANTISSA_MASK) | FLOAT_MIN_NORMAL_BITS;
    /* The exponent is halved, so an odd one gives a bit to the mantissa. */
    bits <<= exponent & 1;
    bits <<= 1;
    exponent >>= 1;
    /* A bit of the root stays when the square with it still fits in what is left of the number. */
    twiceRoot = 0;
    root = 0;
    bit = FLOAT_MIN_NORMAL_BITS << 1;
    while (bit != 0) {
        trial = twiceRoot + bit;
        if (trial <= bits) {
            twiceRoot = trial + bit;
            bits -= trial;
            root += bit;
        }
        bits <<= 1;
        bit = (u32)bit >> 1;
    }
    if (bits != 0) {
        root += root & 1;
    }
    bits = (root >> 1) + FLOAT_HALF_BITS;
    BITS_TO_FLOAT(result, bits + (exponent << FLOAT_MANTISSA_BITS));
    return result;
}
