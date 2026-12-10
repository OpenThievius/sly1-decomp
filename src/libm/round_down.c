/* SPDX-License-Identifier: CC0-1.0 */
/* A float rounded down to an integer. One of the math library's files, each its own object in retail
 * (layout/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

static const f32 g_tenTo30 = 1.0e30f;

/* The float rounded toward minus infinity (floor), by masking the fraction bits; values with no
 * fraction, infinities and NaNs come back unchanged (NaN as x + x). */
f32 RoundDown(f32 x)
{
    s32 bits, exponent, fractionMask;

    FLOAT_TO_BITS(bits, x);
    exponent = ((bits >> FLOAT_MANTISSA_BITS) & FLOAT_EXPONENT_FIELD_MAX) - FLOAT_EXPONENT_BIAS;

    if (exponent < FLOAT_MANTISSA_BITS) {
        /* |x| under 1: 0 for a positive x, -1 for a negative one (the addition raises inexact) */
        if (exponent < 0) {
            if (g_tenTo30 + x > 0.0f) {
                if (bits >= 0) {
                    bits = 0;
                } else if ((bits & FLOAT_ABS_MASK) != 0) {
                    bits = FLOAT_MINUS_ONE_BITS;
                }
            }
        } else {
            /* Clear the fraction bits, after stepping a negative value one unit away from zero */
            fractionMask = FLOAT_MANTISSA_MASK >> exponent;
            if ((bits & fractionMask) == 0) {
                return x;
            }
            if (g_tenTo30 + x > 0.0f) {
                if (bits < 0) {
                    bits += FLOAT_MIN_NORMAL_BITS >> exponent;
                }
                bits &= ~fractionMask;
            }
        }
    } else {
        /* No fraction bits: unchanged, a NaN or infinity as x + x */
        if (exponent == FLOAT_EXPONENT_FIELD_MAX - FLOAT_EXPONENT_BIAS) {
            return x + x;
        }
        return x;
    }
    BITS_TO_FLOAT(x, bits);
    return x;
}
