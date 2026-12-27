/* SPDX-License-Identifier: CC0-1.0 */
/* A float rounded down to an integer (floorf). */
#include "common.h"
#include "float_bits.h"
#include "functions/round_down.h"

static const f32 g_tenTo30 = 1.0e30f;   /* added to mark a result as inexact */

f32 RoundDown(f32 x)
{
    s32 bits, exponent, fractionMask;

    FLOAT_TO_BITS(bits, x);
    exponent = ((bits >> FLOAT_MANTISSA_BITS) & FLOAT_EXPONENT_FIELD_MAX) - FLOAT_EXPONENT_BIAS;

    if (exponent < FLOAT_MANTISSA_BITS) {
        if (exponent < 0) {
            if (g_tenTo30 + x > 0.0f) {
                if (bits >= 0) {
                    bits = 0;
                } else if ((bits & FLOAT_ABS_MASK) != 0) {
                    bits = FLOAT_MINUS_ONE_BITS;
                }
            }
        } else {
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
        if (exponent == FLOAT_EXPONENT_FIELD_MAX - FLOAT_EXPONENT_BIAS) {
            return x + x;
        }
        return x;
    }
    BITS_TO_FLOAT(x, bits);
    return x;
}
