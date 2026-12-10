/* SPDX-License-Identifier: CC0-1.0 */
/* A float times 2 to the power n. One of the math library's files, each its own object in retail
 * (layout/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

f32 CopySign(f32 x, f32 y);

/* 2^25 (g_scaleUp) and 2^-25 (g_scaleDown) shift a denormal's exponent by this much. */
#define SCALE_DENORMAL_EXPONENT 25
/* A power past which any float overflows or underflows, whatever its exponent. */
#define SCALE_HUGE_POWER 50000

static const f32 g_scaleUp = 3.355443200e+07f;
static const f32 g_scaleDown = 2.9802322388e-08f;
static const f32 g_tenTo30 = 1.0e30f;
static const f32 g_tenToMinus30 = 1.0e-30f;

/* x times 2^n for a float (scalbn), by adding n to the exponent bits; handles denormal input,
 * overflow to +-1e30 * 1e30 (infinity) and underflow through a final scaling for denormal
 * results. */
f32 ScaleByPowerOfTwo(f32 x, s32 n)
{
    s32 bits, exponent;

    /* A denormal is scaled up first, so that its exponent is a real one. */
    FLOAT_TO_BITS(bits, x);
    exponent = (bits & FLOAT_EXPONENT_MASK) >> FLOAT_MANTISSA_BITS;
    if (exponent == 0) {
        if ((bits & FLOAT_ABS_MASK) == 0) return x;
        x *= g_scaleUp;
        FLOAT_TO_BITS(bits, x);
        exponent = ((bits & FLOAT_EXPONENT_MASK) >> FLOAT_MANTISSA_BITS) - SCALE_DENORMAL_EXPONENT;
        if (n < -SCALE_HUGE_POWER) return g_tenToMinus30 * x;
    }
    /* Infinity and NaN stay; otherwise add n to the exponent. */
    if (exponent == FLOAT_EXPONENT_FIELD_MAX) return x + x;
    exponent = exponent + n;
    if (exponent >= FLOAT_EXPONENT_FIELD_MAX) {
        return CopySign(g_tenTo30, x) * g_tenTo30;
    }
    if (exponent > 0) {
        BITS_TO_FLOAT(x, (bits & (FLOAT_SIGN_BIT | FLOAT_MANTISSA_MASK)) | (exponent << FLOAT_MANTISSA_BITS));
        return x;
    }
    /* Too small even as a denormal: a signed zero (or an overflow when n is huge); else a denormal
     * built 25 exponent steps up and scaled down. */
    if (exponent <= -SCALE_DENORMAL_EXPONENT) {
        if (n > SCALE_HUGE_POWER) return CopySign(g_tenTo30, x) * g_tenTo30;
        return CopySign(g_tenToMinus30, x) * g_tenToMinus30;
    }
    exponent += SCALE_DENORMAL_EXPONENT;
    BITS_TO_FLOAT(x, (bits & (FLOAT_SIGN_BIT | FLOAT_MANTISSA_MASK)) | (exponent << FLOAT_MANTISSA_BITS));
    return x * g_scaleDown;
}
