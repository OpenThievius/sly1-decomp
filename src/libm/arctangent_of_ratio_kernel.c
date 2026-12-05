/* SPDX-License-Identifier: CC0-1.0 */
/* The arctangent of y / x for floats, in the right quadrant (the kernel, unchecked). One of the math library's files, each its own object in retail
 * (config/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

f32 Arctangent(f32 x);
f32 AbsoluteValue(f32 x);

/* A float's bit fields: the sign, the magnitude (all but the sign), the exponent field of an
 * infinity (a larger magnitude is a NaN), 1.0f, and the exponent's position. */
#define FLOAT_SIGN_BIT 0x80000000
#define FLOAT_MAGNITUDE_MASK 0x7FFFFFFF
#define FLOAT_INFINITY_BITS 0x7F800000
#define FLOAT_ONE_BITS 0x3F800000
#define FLOAT_EXPONENT_SHIFT 23

static const f32 g_tenToMinus30 = 1.0e-30f;
static const f32 g_zero = 0.0f;
static const f32 g_quarterPi = 7.8539818525e-01f;
static const f32 g_halfPi = 1.5707963705e+00f;
static const f32 g_pi = 3.1415925026e+00f;
static const f32 g_piTail = 1.5099578832e-07f;

/* Unchecked two-argument arctangent of y / x in radians, -pi to pi, in the right quadrant:
 * handles zero and infinite arguments by case, otherwise takes Arctangent of |y / x| (or a
 * constant when the exponents differ by more than 60) and folds it into the quadrant from the two
 * signs. */
f32 ArctangentOfRatioKernel(f32 y, f32 x)
{
    s32 xBits, yBits, xMag, yMag, quadrantCase, exponentGap, angleBits;
    f32 angle;

    FLOAT_TO_BITS(xBits, x);
    xMag = xBits & FLOAT_MAGNITUDE_MASK;
    FLOAT_TO_BITS(yBits, y);
    yMag = yBits & FLOAT_MAGNITUDE_MASK;
    /* A NaN in, a NaN out; x = 1 is the plain arctangent. */
    if (xMag > FLOAT_INFINITY_BITS || yMag > FLOAT_INFINITY_BITS) {
        return x + y;
    }
    if (xBits == FLOAT_ONE_BITS) {
        return Arctangent(y);
    }
    /* The quadrant: bit 0 the sign of y, bit 1 the sign of x. */
    quadrantCase = ((u32)yBits >> 31) | ((xBits >> 30) & 2);
    /* y zero, x zero, or either infinite: exact angles by quadrant. */
    if (yMag == 0) {
        switch (quadrantCase) {
        case 0:
        case 1:
            return y;
        case 2:
            return g_pi + g_tenToMinus30;
        case 3:
            return -g_pi - g_tenToMinus30;
        }
    }
    if (xMag == 0) {
        return yBits < 0 ? -g_halfPi - g_tenToMinus30 : g_halfPi + g_tenToMinus30;
    }
    if (xMag == FLOAT_INFINITY_BITS) {
        if (yMag == xMag) {
            switch (quadrantCase) {
            case 0:
                return g_quarterPi + g_tenToMinus30;
            case 1:
                return -g_quarterPi - g_tenToMinus30;
            case 2:
                return 3.0f * g_quarterPi + g_tenToMinus30;
            case 3:
                return -3.0f * g_quarterPi - g_tenToMinus30;
            }
        } else {
            switch (quadrantCase) {
            case 0:
                return g_zero;
            case 1:
                return -g_zero;
            case 2:
                return g_pi + g_tenToMinus30;
            case 3:
                return -g_pi - g_tenToMinus30;
            }
        }
    }
    if (yMag == FLOAT_INFINITY_BITS) {
        return yBits < 0 ? -g_halfPi - g_tenToMinus30 : g_halfPi + g_tenToMinus30;
    }
    /* Otherwise the arctangent of |y / x|, or its limits when the magnitudes are far apart. */
    exponentGap = (yMag - xMag) >> FLOAT_EXPONENT_SHIFT;
    if (exponentGap > 60) {
        angle = g_halfPi + 0.5f * g_piTail;
    } else if (xBits < 0 && exponentGap < -60) {
        angle = 0.0f;
    } else {
        angle = Arctangent(AbsoluteValue(y / x));
    }
    /* Fold the angle into the quadrant. */
    switch (quadrantCase) {
    case 0:
        return angle;
    case 1:
        FLOAT_TO_BITS(angleBits, angle);
        BITS_TO_FLOAT(angle, angleBits ^ FLOAT_SIGN_BIT);
        return angle;
    case 2:
        return g_pi - (angle - g_piTail);
    default:
        return (angle - g_piTail) - g_pi;
    }
}
