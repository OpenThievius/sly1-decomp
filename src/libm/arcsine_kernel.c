/* SPDX-License-Identifier: CC0-1.0 */
/* The arcsine of a float, without the report of errors. */
#include "common.h"
#include "float_bits.h"
#include "functions/absolute_value.h"
#include "functions/arcsine_kernel.h"
#include "functions/square_root_kernel.h"

#define FLOAT_TINY_BITS 0x32000000       /* 2^-27: below it x^3 is lost against x */
#define FLOAT_NEAR_ONE_BITS 0x3F79999A   /* 0.975: from here the root needs no split */

static const f32 g_one = 1.0f;
static const f32 g_tenTo30 = 1.0e30f;
static const f32 g_halfPiHead = 1.5707962513e+00f;
static const f32 g_halfPiTail = 7.5497894159e-08f;
static const f32 g_quarterPiHead = 7.8539818525e-01f;
static const f32 g_numT1 = 1.6666667163e-01f;
static const f32 g_numT2 = -3.2556581497e-01f;
static const f32 g_numT3 = 2.0121252537e-01f;
static const f32 g_numT4 = -4.0055535734e-02f;
static const f32 g_numT5 = 7.9153501429e-04f;
static const f32 g_numT6 = 3.4793309169e-05f;
static const f32 g_denT1 = -2.4033949375e+00f;
static const f32 g_denT2 = 2.0209457874e+00f;
static const f32 g_denT3 = -6.8828397989e-01f;
static const f32 g_denT4 = 7.7038154006e-02f;

/* Their ratio is (asin(r) - r) / r, for z = r^2. */
#define ASIN_NUMERATOR(z) \
    ((z) * (g_numT1 + (z) * (g_numT2 + (z) * (g_numT3 + (z) * (g_numT4 + (z) * (g_numT5 + (z) * g_numT6))))))
#define ASIN_DENOMINATOR(z) (g_one + (z) * (g_denT1 + (z) * (g_denT2 + (z) * (g_denT3 + (z) * g_denT4))))

/* In radians, -pi/2 to pi/2; NaN outside -1 to 1. */
f32 ArcsineKernel(f32 x)
{
    s32 bits, magnitude, rootBits;
    f32 reduced, scratch, num, den, root, ratio, tail;

    FLOAT_TO_BITS(bits, x);
    magnitude = bits & FLOAT_ABS_MASK;
    if (magnitude == FLOAT_ONE_BITS) {
        return x * g_halfPiHead + x * g_halfPiTail;
    }
    if (magnitude > FLOAT_ONE_BITS) {
        return (x - x) / (x - x);
    }
    if (magnitude < FLOAT_HALF_BITS) {
        if (magnitude < FLOAT_TINY_BITS) {
            /* Always true: the sum marks the result as inexact. */
            if (g_tenTo30 + x > g_one) {
                return x;
            }
        } else {
            reduced = x * x;
        }
        num = ASIN_NUMERATOR(reduced);
        den = ASIN_DENOMINATOR(reduced);
        scratch = num / den;
        return x + x * scratch;
    }
    /* |x| >= 0.5: pi/2 - 2 asin(sqrt((1 - |x|) / 2)) */
    scratch = g_one - AbsoluteValue(x);
    reduced = scratch * 0.5f;
    num = ASIN_NUMERATOR(reduced);
    den = ASIN_DENOMINATOR(reduced);
    root = SquareRootKernel(reduced);
    if (magnitude >= FLOAT_NEAR_ONE_BITS) {
        scratch = num / den;
        reduced = g_halfPiHead - (2.0f * (root + root * scratch) - g_halfPiTail);
    } else {
        /* The root in two parts, scratch and tail, for precision. */
        FLOAT_HEAD(scratch, root, rootBits);
        tail = (reduced - scratch * scratch) / (root + scratch);
        ratio = num / den;
        num = 2.0f * root * ratio - (g_halfPiTail - 2.0f * tail);
        den = g_quarterPiHead - 2.0f * scratch;
        reduced = g_quarterPiHead - (num - den);
    }
    if (bits > 0) {
        return reduced;
    }
    return -reduced;
}
