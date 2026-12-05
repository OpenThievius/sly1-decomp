/* SPDX-License-Identifier: CC0-1.0 */
/* A float rounded down to an integer. One of the math library's files, each its own object in retail
 * (config/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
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
    exponent = ((bits >> 23) & 0xff) - 0x7f;

    if (exponent < 0x17) {
        /* |x| under 1: 0 for a positive x, -1 for a negative one (the addition raises inexact) */
        if (exponent < 0) {
            if (g_tenTo30 + x > 0.0f) {
                if (bits >= 0) {
                    bits = 0;
                } else if ((bits & 0x7fffffff) != 0) {
                    bits = 0xbf800000;
                }
            }
        } else {
            /* Clear the fraction bits, after stepping a negative value one unit away from zero */
            fractionMask = 0x7fffff >> exponent;
            if ((bits & fractionMask) == 0) {
                return x;
            }
            if (g_tenTo30 + x > 0.0f) {
                if (bits < 0) {
                    bits += 0x800000 >> exponent;
                }
                bits &= ~fractionMask;
            }
        }
    } else {
        /* No fraction bits: unchanged, a NaN or infinity as x + x */
        if (exponent == 0x80) {
            return x + x;
        }
        return x;
    }
    BITS_TO_FLOAT(x, bits);
    return x;
}
