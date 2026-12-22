/* SPDX-License-Identifier: CC0-1.0 */
/* The cosine of an angle near zero. */
#include "common.h"
#include "float_bits.h"
#include "functions/cosine_kernel.h"

/* The angles, as bits, that choose the form. */
#define COSINE_TINY_BITS 0x32000000             /* 2^-27: below it cos x is 1 */
#define COSINE_SHORT_FORM_BITS 0x3E99999A       /* 0.3: below it 1 - x^2 / 2 loses no precision */
#define COSINE_FIXED_QUARTER_BITS 0x3F480000    /* 0.78125: above it `quarter` is 0.28125 */

#define COSINE_QUARTER_EXPONENT_STEP 0x01000000 /* off a float's bits, divides it by 4 */

static const f32 g_one = 1.0f;
static const f32 g_cosX4 = 4.1666667908e-02f;
static const f32 g_cosX6 = -1.3888889225e-03f;
static const f32 g_cosX8 = 2.4801587642e-05f;
static const f32 g_cosX10 = -2.7557314297e-07f;
static const f32 g_cosX12 = 2.0875723372e-09f;
static const f32 g_cosX14 = -1.1359647598e-11f;

/* The cosine of x + y, for x up to about pi/4 and y the small rest of an angle that was reduced: a
 * polynomial in x squared. */
f32 CosineKernel(f32 x, f32 y)
{
    s32 bits, magnitude;
    f32 x2, poly, x2Poly, quarter;

    FLOAT_TO_BITS(bits, x);
    magnitude = bits & FLOAT_ABS_MASK;
    if (magnitude < COSINE_TINY_BITS && (s32)x == 0) {
        return g_one;
    }
    x2 = x * x;
    poly = x2 * (x2 * (x2 * (x2 * (x2 * g_cosX14 + g_cosX12) + g_cosX10) + g_cosX8) + g_cosX6) + g_cosX4;
    x2Poly = x2 * poly;
    if (magnitude < COSINE_SHORT_FORM_BITS) {
        return g_one - (0.5f * x2 - (x2 * x2Poly - x * y));
    }
    /* About x / 4 is taken off both 1 and x^2 / 2, which is exact. */
    if (magnitude > COSINE_FIXED_QUARTER_BITS) {
        quarter = 0.28125f;
    } else {
        BITS_TO_FLOAT(quarter, magnitude - COSINE_QUARTER_EXPONENT_STEP);
    }
    return (g_one - quarter) - ((0.5f * x2 - quarter) - (x2 * x2Poly - x * y));
}
