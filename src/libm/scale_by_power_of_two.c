/* SPDX-License-Identifier: CC0-1.0 */
/* A float times a power of two (scalbnf). */
#include "common.h"
#include "float_bits.h"
#include "functions/copy_sign.h"
#include "functions/scale_by_power_of_two.h"

#define SCALE_DENORMAL_EXPONENT 25  /* how far a denormal is scaled up, to have an exponent */
#define SCALE_HUGE_POWER 50000      /* any float overflows or underflows, even if the sum of exponents does not say so */

static const f32 g_scaleUp = 3.355443200e+07f;      /* 2^25 */
static const f32 g_scaleDown = 2.9802322388e-08f;   /* 2^-25 */
static const f32 g_tenTo30 = 1.0e30f;
static const f32 g_tenToMinus30 = 1.0e-30f;

f32 ScaleByPowerOfTwo(f32 x, s32 n)
{
    s32 bits, exponent;

    FLOAT_TO_BITS(bits, x);
    exponent = (bits & FLOAT_EXPONENT_MASK) >> FLOAT_MANTISSA_BITS;
    if (exponent == 0) {
        if ((bits & FLOAT_ABS_MASK) == 0) {
            return x;
        }
        x *= g_scaleUp;
        FLOAT_TO_BITS(bits, x);
        exponent = ((bits & FLOAT_EXPONENT_MASK) >> FLOAT_MANTISSA_BITS) - SCALE_DENORMAL_EXPONENT;
        if (n < -SCALE_HUGE_POWER) {
            return g_tenToMinus30 * x;
        }
    }
    if (exponent == FLOAT_EXPONENT_FIELD_MAX) {
        return x + x;
    }
    exponent += n;
    if (exponent >= FLOAT_EXPONENT_FIELD_MAX) {
        return CopySign(g_tenTo30, x) * g_tenTo30;
    }
    if (exponent > 0) {
        BITS_TO_FLOAT(x, (bits & (FLOAT_SIGN_BIT | FLOAT_MANTISSA_MASK)) | (exponent << FLOAT_MANTISSA_BITS));
        return x;
    }
    if (exponent <= -SCALE_DENORMAL_EXPONENT) {
        if (n > SCALE_HUGE_POWER) {
            return CopySign(g_tenTo30, x) * g_tenTo30;
        }
        return CopySign(g_tenToMinus30, x) * g_tenToMinus30;
    }
    /* The result is a denormal. */
    exponent += SCALE_DENORMAL_EXPONENT;
    BITS_TO_FLOAT(x, (bits & (FLOAT_SIGN_BIT | FLOAT_MANTISSA_MASK)) | (exponent << FLOAT_MANTISSA_BITS));
    return x * g_scaleDown;
}
