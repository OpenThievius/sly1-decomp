/* SPDX-License-Identifier: CC0-1.0 */
/* A float times 2 to the power n. One of the math library's files, each its own object in retail
 * (config/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

f32 CopySign(f32 x, f32 y);

static const f32 g_scaleUp = 3.355443200e+07f;
static const f32 g_scaleDown = 2.9802322388e-08f;
static const f32 g_tenTo30 = 1.0e30f;
static const f32 g_tenToMinus30 = 1.0e-30f;

/* x times 2^n for a float (scalbn), by adding n to the exponent bits; handles denormal input,
 * overflow to +-1e30 * 1e30 (infinity) and underflow through a final scaling for denormal
 * results. */
f32 ScaleByPowerOfTwo(f32 x, s32 n)
{
    s32 rawBits, bits, exponent;

    /* A denormal is scaled up first, so that its exponent is a real one. */
    FLOAT_TO_BITS(rawBits, x);
    bits = rawBits;
    exponent = (bits & 0x7F800000) >> 23;
    if (exponent == 0) {
        if ((bits & 0x7FFFFFFF) == 0) return x;
        x *= g_scaleUp;
        FLOAT_TO_BITS(rawBits, x);
        bits = rawBits;
        exponent = ((bits & 0x7F800000) >> 23) - 25;
        if (n < -50000) return g_tenToMinus30 * x;
    }
    /* Infinity and NaN stay; otherwise add n to the exponent. */
    if (exponent == 0xFF) return x + x;
    exponent = exponent + n;
    if (exponent > 0xFE) {
        return CopySign(g_tenTo30, x) * g_tenTo30;
    }
    if (exponent > 0) {
        BITS_TO_FLOAT(x, (bits & 0x807FFFFF) | (exponent << 23));
        return x;
    }
    /* Too small even as a denormal: a signed zero (or an overflow when n is huge); else a denormal
     * built 25 exponent steps up and scaled down. */
    if (exponent < -24) {
        if (n > 50000) return CopySign(g_tenTo30, x) * g_tenTo30;
        return CopySign(g_tenToMinus30, x) * g_tenToMinus30;
    }
    exponent += 25;
    BITS_TO_FLOAT(x, (bits & 0x807FFFFF) | (exponent << 23));
    return x * g_scaleDown;
}
