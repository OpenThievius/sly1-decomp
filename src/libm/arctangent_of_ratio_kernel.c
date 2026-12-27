/* SPDX-License-Identifier: CC0-1.0 */
/* The arctangent of y / x for floats, without the report of errors. */
#include "common.h"
#include "float_bits.h"
#include "functions/absolute_value.h"
#include "functions/arctangent.h"
#include "functions/arctangent_of_ratio_kernel.h"

static const f32 g_tenToMinus30 = 1.0e-30f;     /* added to mark a result as inexact */
static const f32 g_zero = 0.0f;
static const f32 g_quarterPi = 7.8539818525e-01f;
static const f32 g_halfPi = 1.5707963705e+00f;
static const f32 g_pi = 3.1415925026e+00f;
static const f32 g_piTail = 1.5099578832e-07f;

/* In radians, -pi to pi, by the quadrant of the point (x, y). */
f32 ArctangentOfRatioKernel(f32 y, f32 x)
{
    s32 xBits, yBits, xMag, yMag, quadrant, exponentGap, angleBits;
    f32 angle;

    FLOAT_TO_BITS(xBits, x);
    xMag = xBits & FLOAT_ABS_MASK;
    FLOAT_TO_BITS(yBits, y);
    yMag = yBits & FLOAT_ABS_MASK;
    if (xMag > FLOAT_INFINITY_BITS || yMag > FLOAT_INFINITY_BITS) {
        return x + y;
    }
    if (xBits == FLOAT_ONE_BITS) {
        return Arctangent(y);
    }
    /* The quadrant: bit 0 the sign of y, bit 1 the sign of x. */
    quadrant = ((u32)yBits >> 31) | ((xBits >> 30) & 2);
    if (yMag == 0) {
        switch (quadrant) {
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
            switch (quadrant) {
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
            switch (quadrant) {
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
    /* The angle in the first quadrant, or its limits when the magnitudes are far apart. */
    exponentGap = (yMag - xMag) >> FLOAT_MANTISSA_BITS;
    if (exponentGap > 60) {
        angle = g_halfPi + 0.5f * g_piTail;
    } else if (xBits < 0 && exponentGap < -60) {
        angle = 0.0f;
    } else {
        angle = Arctangent(AbsoluteValue(y / x));
    }
    switch (quadrant) {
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
