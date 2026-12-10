/* SPDX-License-Identifier: CC0-1.0 */
/* The arccosine of a float (the kernel, unchecked). One of the math library's files, each its own object in retail
 * (layout/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

f32 SquareRootKernel(f32 x);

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

#define ACOS_TINY_BITS 0x23000000 // 2^-57: below it pi/2 - x rounds to pi/2

/* The numerator and denominator of the rational approximation every range uses: their ratio is
 * (asin(r) - r) / r for z = r^2. */
#define ASIN_NUMERATOR(z) ((z) * (g_numT1 + (z) * (g_numT2 + (z) * (g_numT3 + (z) * (g_numT4 + (z) * (g_numT5 + (z) * g_numT6))))))
#define ASIN_DENOMINATOR(z) (g_one + (z) * (g_denT1 + (z) * (g_denT2 + (z) * (g_denT3 + (z) * g_denT4))))

/* Unchecked arccosine in radians, 0 to pi: three ranges (|x| < 0.5, x <= -0.5, x >= 0.5) each
 * with a rational polynomial in polyInput (x squared, or (1 -+ x) / 2) and the square root
 * kernel; returns 0 for x = 1, pi for x = -1 and NaN for |x| > 1. */
f32 ArccosineKernel(f32 x)
{
    f32 polyInput, num, den, ratio, root, head, tail;
    s32 bits, magnitude, headBits;

    FLOAT_TO_BITS(bits, x);
    magnitude = bits & FLOAT_ABS_MASK;

    /* |x| = 1 is exact; |x| > 1 has no arccosine */
    if (magnitude == FLOAT_ONE_BITS) {
        if (bits > 0) {
            return 0.0f;
        }
        return g_pi + 2.0f * g_halfPiTail;
    } else if (magnitude > FLOAT_ONE_BITS) {
        return (x - x) / (x - x);
    }
    /* |x| < 0.5: pi/2 - asin(x), the polynomial in x squared (pi/2 alone when x is tiny) */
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
        /* x >= 0.5: 2 asin(sqrt((1 - x) / 2)), the root split into a short head and a tail
         * for precision */
        polyInput = (g_one - x) * 0.5f;
        root = SquareRootKernel(polyInput);
        head = root;
        FLOAT_TO_BITS(headBits, head);
        BITS_TO_FLOAT(head, headBits & FLOAT_HIGH_HALF_MASK);
        tail = (polyInput - head * head) / (root + head);
        num = ASIN_NUMERATOR(polyInput);
        den = ASIN_DENOMINATOR(polyInput);
        ratio = num / den;
        return 2.0f * (head + (ratio * root + tail));
    }
}
