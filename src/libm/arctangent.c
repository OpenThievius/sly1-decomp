/* SPDX-License-Identifier: CC0-1.0 */
/* The arctangent of a float. One of the math library's files, each its own object in retail
 * (layout/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

f32 AbsoluteValue(f32 x);

static const f32 g_atanAnchorHead[] = { 0.4636476f, 0.7853981f, 0.9827937f, 1.5707963f };
static const f32 g_atanAnchorTail[] = { 5.0121582e-09f, 3.7748947e-08f, 3.4473217e-08f, 7.5497894e-08f };
static const f32 g_atanCoefficients[] = { 0.33333334f, -0.2f, 0.14285715f, -0.111111104f, 0.09090887f, -0.07691876f, 0.06661073f, -0.058335703f, 0.04976878f, -0.03653157f, 0.01628582f };
static const f32 g_one = 1.0f;
static const f32 g_tenTo30 = 1.0e30f;

/* The bit patterns of |x| that choose the reduction. */
#define ATAN_HUGE_BITS 0x50800000        /* 2^34: from here the result is +-pi/2 */
#define ATAN_SERIES_ONLY_BITS 0x3EE00000 /* 7/16: below it, the series alone */
#define ATAN_TINY_BITS 0x31000000        /* 2^-29: below it, x itself */
#define ATAN_ANCHOR_1_BITS 0x3F300000    /* 11/16: from here, pi/4 */
#define ATAN_ANCHOR_2_BITS 0x3F980000    /* 19/16: from here, atan(3/2) */
#define ATAN_ANCHOR_3_BITS 0x401C0000    /* 39/16: from here, pi/2 */

/* The anchors' indices in g_atanAnchorHead and g_atanAnchorTail (none: the series alone). */
#define ATAN_ANCHOR_NONE -1
#define ATAN_ANCHOR_HALF 0
#define ATAN_ANCHOR_QUARTER_PI 1
#define ATAN_ANCHOR_THREE_HALVES 2
#define ATAN_ANCHOR_HALF_PI 3

/* Arctangent of a float in radians, -pi/2 to pi/2: |x| is reduced to one of four anchor angles
 * (0.4636, pi/4, 0.9828, pi/2) by an angle-subtraction identity, then an 11-term series; tiny x
 * returns x, huge x +-pi/2, NaN returns NaN. */
f32 Arctangent(f32 x)
{
    s32 bits;
    s32 magnitude;
    s32 anchor;
    f32 xSquared, xFourth, oddSum, evenSum, angle;

    FLOAT_TO_BITS(bits, x);
    magnitude = bits & FLOAT_ABS_MASK;
    /* |x| of 2^34 or more: +-pi/2, or NaN for a NaN */
    if (magnitude >= ATAN_HUGE_BITS) {
        if (magnitude > FLOAT_INFINITY_BITS) {
            return x + x;
        }
        if (bits > 0) {
            return g_atanAnchorHead[ATAN_ANCHOR_HALF_PI] + g_atanAnchorTail[ATAN_ANCHOR_HALF_PI];
        }
        return -g_atanAnchorHead[ATAN_ANCHOR_HALF_PI] - g_atanAnchorTail[ATAN_ANCHOR_HALF_PI];
    }
    /* |x| under 7/16: the series alone, or x itself when x is tiny (raising inexact) */
    if (magnitude < ATAN_SERIES_ONLY_BITS) {
        if (magnitude < ATAN_TINY_BITS) {
            if (g_tenTo30 + x > g_one) {
                return x;
            }
        }
        anchor = ATAN_ANCHOR_NONE;
    } else {
        /* Otherwise reduce |x| to the anchor nearest it: atan(1/2), pi/4, atan(3/2) or pi/2 */
        x = AbsoluteValue(x);
        if (magnitude < ATAN_ANCHOR_2_BITS) {
            if (magnitude < ATAN_ANCHOR_1_BITS) {
                anchor = ATAN_ANCHOR_HALF;
                x = (2.0f * x - g_one) / (2.0f + x);
            } else {
                anchor = ATAN_ANCHOR_QUARTER_PI;
                x = (x - g_one) / (x + g_one);
            }
        } else {
            if (magnitude < ATAN_ANCHOR_3_BITS) {
                anchor = ATAN_ANCHOR_THREE_HALVES;
                x = (x - 1.5f) / (g_one + 1.5f * x);
            } else {
                anchor = ATAN_ANCHOR_HALF_PI;
                x = -1.0f / x;
            }
        }
    }
    /* The series in x, split into odd and even terms of x^4 */
    xSquared = x * x;
    xFourth = xSquared * xSquared;
    oddSum = xSquared * (g_atanCoefficients[0] + xFourth * (g_atanCoefficients[2] + xFourth * (g_atanCoefficients[4] + xFourth * (g_atanCoefficients[6] + xFourth * (g_atanCoefficients[8] + xFourth * g_atanCoefficients[10])))));
    evenSum = xFourth * (g_atanCoefficients[1] + xFourth * (g_atanCoefficients[3] + xFourth * (g_atanCoefficients[5] + xFourth * (g_atanCoefficients[7] + xFourth * g_atanCoefficients[9]))));
    if (anchor < 0) {
        return x - x * (oddSum + evenSum);
    }
    /* The anchor's angle plus the reduced angle, with the sign of the original x */
    angle = g_atanAnchorHead[anchor] - ((x * (oddSum + evenSum) - g_atanAnchorTail[anchor]) - x);
    return bits < 0 ? -angle : angle;
}
