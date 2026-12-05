/* SPDX-License-Identifier: CC0-1.0 */
/* The arctangent of a float. One of the math library's files, each its own object in retail
 * (config/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

f32 AbsoluteValue(f32 x);

static const f32 g_atanAnchorHead[] = { 0.4636476f, 0.7853981f, 0.9827937f, 1.5707963f };
static const f32 g_atanAnchorTail[] = { 5.0121582e-09f, 3.7748947e-08f, 3.4473217e-08f, 7.5497894e-08f };
static const f32 g_atanCoefficients[] = { 0.33333334f, -0.2f, 0.14285715f, -0.111111104f, 0.09090887f, -0.07691876f, 0.06661073f, -0.058335703f, 0.04976878f, -0.03653157f, 0.01628582f };
static const f32 g_one = 1.0f;
static const f32 g_tenTo30 = 1.0e30f;

/* Arctangent of a float in radians, -pi/2 to pi/2: |x| is reduced to one of four anchor angles
 * (0.4636, pi/4, 0.9828, pi/2) by an angle-subtraction identity, then an 11-term series; tiny x
 * returns x, huge x +-pi/2, NaN returns NaN. */
f32 Arctangent(f32 x)
{
    s32 bits;
    s32 magnitude;
    s32 anchor;
    f32 x2, x4, oddSum, evenSum, angle;

    FLOAT_TO_BITS(bits, x);
    magnitude = bits & 0x7FFFFFFF;
    /* |x| of 2^34 or more: +-pi/2, or NaN for a NaN */
    if (magnitude >= 0x50800000) {
        if (magnitude > 0x7F800000) {
            return x + x;
        }
        if (bits > 0) {
            return g_atanAnchorHead[3] + g_atanAnchorTail[3];
        }
        return -g_atanAnchorHead[3] - g_atanAnchorTail[3];
    }
    /* |x| under 7/16: the series alone, or x itself when x is tiny (raising inexact) */
    if (magnitude < 0x3EE00000) {
        if (magnitude < 0x31000000) {
            if (g_tenTo30 + x > g_one) {
                return x;
            }
        }
        anchor = -1;
    } else {
        /* Otherwise reduce |x| to the anchor nearest it: atan(1/2), pi/4, atan(3/2) or pi/2 */
        x = AbsoluteValue(x);
        if (magnitude < 0x3F980000) {
            if (magnitude < 0x3F300000) {
                anchor = 0;
                x = (2.0f * x - g_one) / (2.0f + x);
            } else {
                anchor = 1;
                x = (x - g_one) / (x + g_one);
            }
        } else {
            if (magnitude < 0x401C0000) {
                anchor = 2;
                x = (x - 1.5f) / (g_one + 1.5f * x);
            } else {
                anchor = 3;
                x = -1.0f / x;
            }
        }
    }
    /* The series in x, split into odd and even terms of x^4 */
    x2 = x * x;
    x4 = x2 * x2;
    oddSum = x2 * (g_atanCoefficients[0] + x4 * (g_atanCoefficients[2] + x4 * (g_atanCoefficients[4] + x4 * (g_atanCoefficients[6] + x4 * (g_atanCoefficients[8] + x4 * g_atanCoefficients[10])))));
    evenSum = x4 * (g_atanCoefficients[1] + x4 * (g_atanCoefficients[3] + x4 * (g_atanCoefficients[5] + x4 * (g_atanCoefficients[7] + x4 * g_atanCoefficients[9]))));
    if (anchor < 0) {
        return x - x * (oddSum + evenSum);
    }
    /* The anchor's angle plus the reduced angle, with the sign of the original x */
    angle = g_atanAnchorHead[anchor] - ((x * (oddSum + evenSum) - g_atanAnchorTail[anchor]) - x);
    return bits < 0 ? -angle : angle;
}
