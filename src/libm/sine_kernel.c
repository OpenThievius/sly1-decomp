/* SPDX-License-Identifier: CC0-1.0 */
/* The sine of an angle near zero. */
#include "common.h"
#include "float_bits.h"
#include "functions/sine_kernel.h"

#define SINE_TINY_BITS 0x32000000   /* 2^-27: below it sin x is x */

static const f32 g_half = 0.5f;
static const f32 g_sinX3 = -1.6666667163e-01f;
static const f32 g_sinX5 = 8.3333337680e-03f;
static const f32 g_sinX7 = -1.9841270114e-04f;
static const f32 g_sinX9 = 2.7557314297e-06f;
static const f32 g_sinX11 = -2.5050759689e-08f;
static const f32 g_sinX13 = 1.5896910177e-10f;

/* The sine of x + y, for x up to about pi/4 and y the small rest of an angle that was reduced, if it has
 * one: a polynomial in x. */
f32 SineKernel(s32 hasTail, f32 x, f32 y)
{
    s32 bits, magnitude;
    f32 x2, x3, poly;

    FLOAT_TO_BITS(bits, x);
    magnitude = bits & FLOAT_ABS_MASK;
    if (magnitude < SINE_TINY_BITS && (s32)x == 0) {
        return x;
    }
    x2 = x * x;
    x3 = x2 * x;
    poly = x2 * (x2 * (x2 * (x2 * g_sinX13 + g_sinX11) + g_sinX9) + g_sinX7) + g_sinX5;
    if (hasTail == 0) {
        return x + x3 * (x2 * poly + g_sinX3);
    }
    return x - ((x2 * (y * g_half - x3 * poly) - y) - x3 * g_sinX3);
}
