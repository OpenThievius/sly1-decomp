/* SPDX-License-Identifier: CC0-1.0 */
/* The arccosine of a float, without the report of errors. */
#include "common.h"
#include "float_bits.h"
#include "functions/arccosine_kernel.h"
#include "functions/square_root_kernel.h"

static const f32 g_one = 1.0f;
static const f32 g_pi = 3.1415925026e+00f;
static const f32 g_halfPiHead = 1.5707962513e+00f;
static const f32 g_halfPiTail = 7.5497894159e-08f;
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

#define ACOS_TINY_BITS 0x23000000 /* 2^-57: below it pi/2 - x is pi/2 */

/* Their ratio is (asin(r) - r) / r, for z = r^2. */
#define ASIN_NUMERATOR(z) \
    ((z) * (g_numT1 + (z) * (g_numT2 + (z) * (g_numT3 + (z) * (g_numT4 + (z) * (g_numT5 + (z) * g_numT6))))))
#define ASIN_DENOMINATOR(z) (g_one + (z) * (g_denT1 + (z) * (g_denT2 + (z) * (g_denT3 + (z) * g_denT4))))

/* In radians, 0 to pi; NaN outside -1 to 1. */
f32 ArccosineKernel(f32 x)
{
    f32 polyInput, num, den, ratio, root, head, tail;
    s32 bits, magnitude, headBits;

    FLOAT_TO_BITS(bits, x);
    magnitude = bits & FLOAT_ABS_MASK;

    if (magnitude == FLOAT_ONE_BITS) {
        if (bits > 0) {
            return 0.0f;
        }
        return g_pi + 2.0f * g_halfPiTail;
    } else if (magnitude > FLOAT_ONE_BITS) {
        return (x - x) / (x - x);
    }
    /* |x| < 0.5: pi/2 - asin(x) */
    if (magnitude < FLOAT_HALF_BITS) {
        if (magnitude <= ACOS_TINY_BITS) {
            return g_halfPiHead + g_halfPiTail;
        }
        polyInput = x * x;
        num = ASIN_NUMERATOR(polyInput);
        den = ASIN_DENOMINATOR(polyInput);
        ratio = num / den;
        return g_halfPiHead - (x - (g_halfPiTail - x * ratio));
    } else if (bits < 0) {
        /* x <= -0.5: pi - 2 asin(sqrt((1 + x) / 2)) */
        polyInput = (g_one + x) * 0.5f;
        num = ASIN_NUMERATOR(polyInput);
        den = ASIN_DENOMINATOR(polyInput);
        root = SquareRootKernel(polyInput);
        ratio = num / den;
        return g_pi - 2.0f * (root + (ratio * root - g_halfPiTail));
    } else {
        /* x >= 0.5: 2 asin(sqrt((1 - x) / 2)), the root in two parts for precision */
        polyInput = (g_one - x) * 0.5f;
        root = SquareRootKernel(polyInput);
        head = root;
        FLOAT_HEAD(head, head, headBits);
        tail = (polyInput - head * head) / (root + head);
        num = ASIN_NUMERATOR(polyInput);
        den = ASIN_DENOMINATOR(polyInput);
        ratio = num / den;
        return 2.0f * (head + (ratio * root + tail));
    }
}
