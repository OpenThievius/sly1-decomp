/* SPDX-License-Identifier: CC0-1.0 */
/* The base-10 logarithm of a float (the kernel, unchecked). One of the math library's files, each its own object in retail
 * (layout/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

f32 LogarithmKernel(f32 x);

static const f32 g_scaleUp = 3.3554432000e+07f;
static const f32 g_invLn10 = 4.3429449201e-01f;
static const f32 g_log10Of2Head = 3.0102920532e-01f;
static const f32 g_log10Of2Tail = 7.9034151668e-07f;
static const f32 g_zero = 0.0f;

/* Unchecked base-10 logarithm: the exponent and the logarithm of the mantissa scaled by log10(2)
 * and 1/ln(10) pieces; -infinity for 0 and NaN for a negative. */
f32 LogarithmBase10Kernel(f32 x)
{
    s32 bits, exponent, neg;
    f32 exponentF;

    /* Zero, a negative, and a denormal (scaled up by 2^25 first). */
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
    /* Infinity and NaN give themselves. */
    if (bits >= FLOAT_INFINITY_BITS) {
        return x + x;
    }
    /* x = 2^exponent times a mantissa in [1, 2), or in [0.5, 1) with the exponent one higher
     * when it is negative. */
    exponent += (bits >> FLOAT_MANTISSA_BITS) - FLOAT_EXPONENT_BIAS;
    neg = (u32)exponent >> 31;
    bits = (bits & FLOAT_MANTISSA_MASK) | ((FLOAT_EXPONENT_BIAS - neg) << FLOAT_MANTISSA_BITS);
    exponentF = (f32)(exponent + neg);
    BITS_TO_FLOAT(x, bits);
    return (exponentF * g_log10Of2Tail + LogarithmKernel(x) * g_invLn10) + exponentF * g_log10Of2Head;
}
