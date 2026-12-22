/* SPDX-License-Identifier: CC0-1.0 */
/* The base-10 logarithm of a float, without the report of errors. */
#include "common.h"
#include "float_bits.h"
#include "functions/logarithm_base10_kernel.h"
#include "functions/logarithm_kernel.h"

static const f32 g_scaleUp = 3.3554432000e+07f;     /* 2^25, for a denormal */
static const f32 g_invLn10 = 4.3429449201e-01f;
static const f32 g_log10Of2Head = 3.0102920532e-01f;
static const f32 g_log10Of2Tail = 7.9034151668e-07f;
static const f32 g_zero = 0.0f;

/* Minus infinity for zero, and NaN below. */
f32 LogarithmBase10Kernel(f32 x)
{
    s32 bits, exponent, neg;
    f32 exponentF;

    FLOAT_TO_BITS(bits, x);
    exponent = 0;
    if (bits < FLOAT_MIN_NORMAL_BITS) {
        if ((bits & FLOAT_ABS_MASK) == 0) {
            return -g_scaleUp / g_zero;
        }
        if (bits < 0) {
            return (x - x) / g_zero;
        }
        exponent -= 25;
        x *= g_scaleUp;
        FLOAT_TO_BITS(bits, x);
    }
    if (bits >= FLOAT_INFINITY_BITS) {
        return x + x;
    }
    /* x = 2^(exponent + neg) times a number from 1 to 2, or from 1/2 to 1 for a negative exponent. */
    exponent += (bits >> FLOAT_MANTISSA_BITS) - FLOAT_EXPONENT_BIAS;
    neg = (u32)exponent >> 31;
    bits = (bits & FLOAT_MANTISSA_MASK) | ((FLOAT_EXPONENT_BIAS - neg) << FLOAT_MANTISSA_BITS);
    exponentF = (f32)(exponent + neg);
    BITS_TO_FLOAT(x, bits);
    return (exponentF * g_log10Of2Tail + LogarithmKernel(x) * g_invLn10) + exponentF * g_log10Of2Head;
}
