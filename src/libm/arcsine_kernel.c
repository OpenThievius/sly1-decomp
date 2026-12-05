/* SPDX-License-Identifier: CC0-1.0 */
/* The arcsine of a float (the kernel, unchecked). One of the math library's files, each its own object in retail
 * (config/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

f32 AbsoluteValue(f32 x);
f32 SquareRootKernel(f32 x);

#define FLOAT_MAGNITUDE_MASK 0x7FFFFFFF
#define FLOAT_ONE_BITS 0x3F800000        /* 1.0 */
#define FLOAT_HALF_BITS 0x3F000000       /* 0.5 */
#define FLOAT_TINY_BITS 0x32000000       /* 2^-27: below it x^3 is lost against x */
#define FLOAT_NEAR_ONE_BITS 0x3F79999A   /* 0.975: from here the root needs no split */
#define FLOAT_HIGH_HALF_MASK 0xFFFFF000  /* keeps the top 11 fraction bits, for an exact square */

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

/* Unchecked arcsine in radians, -pi/2 to pi/2: a rational polynomial for |x| < 0.5, else a
 * square-root identity; returns x for tiny x, +-pi/2 for |x| = 1 and NaN for |x| > 1. */
f32 ArcsineKernel(f32 x)
{
    s32 bits, magnitude, rootBits;
    f32 reduced, scratch, num, den, root, ratio, tail;

    FLOAT_TO_BITS(bits, x);
    magnitude = bits & FLOAT_MAGNITUDE_MASK;
    /* |x| = 1 gives +-pi/2 and |x| > 1 a NaN. */
    if (magnitude == FLOAT_ONE_BITS) {
        return x * g_halfPiHead + x * g_halfPiTail;
    }
    if (magnitude > FLOAT_ONE_BITS) {
        return (x - x) / (x - x);
    }
    /* |x| < 0.5: x + x^3 R(x^2), R a rational approximation (x itself when tiny). */
    if (magnitude < FLOAT_HALF_BITS) {
        if (magnitude < FLOAT_TINY_BITS) {
            /* Returns x, raising inexact unless x is 0. */
            if (g_tenTo30 + x > g_one) {
                return x;
            }
        } else {
            reduced = x * x;
        }
        num = reduced * (g_numT1 + reduced * (g_numT2 + reduced * (g_numT3 + reduced * (g_numT4 + reduced * (g_numT5 + reduced * g_numT6)))));
        den = g_one + reduced * (g_denT1 + reduced * (g_denT2 + reduced * (g_denT3 + reduced * g_denT4)));
        scratch = num / den;
        return x + x * scratch;
    }
    /* |x| >= 0.5: pi/2 - 2 asin(sqrt((1 - |x|) / 2)), the root split near 1 for
     * accuracy. */
    scratch = g_one - AbsoluteValue(x);
    reduced = scratch * 0.5f;
    num = reduced * (g_numT1 + reduced * (g_numT2 + reduced * (g_numT3 + reduced * (g_numT4 + reduced * (g_numT5 + reduced * g_numT6)))));
    den = g_one + reduced * (g_denT1 + reduced * (g_denT2 + reduced * (g_denT3 + reduced * g_denT4)));
    root = SquareRootKernel(reduced);
    if (magnitude >= FLOAT_NEAR_ONE_BITS) {
        scratch = num / den;
        reduced = g_halfPiHead - (2.0f * (root + root * scratch) - g_halfPiTail);
    } else {
        FLOAT_TO_BITS(rootBits, root);
        rootBits &= FLOAT_HIGH_HALF_MASK;
        BITS_TO_FLOAT(scratch, rootBits);
        /* root = scratch + tail exactly enough: tail = (reduced - scratch^2) / (root + scratch). */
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
