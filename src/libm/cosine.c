/* SPDX-License-Identifier: CC0-1.0 */
/* The cosine of a float (cosf). */
#include "common.h"
#include "float_bits.h"
#include "functions/cosine.h"
#include "functions/cosine_kernel.h"
#include "functions/reduce_by_half_pi.h"
#include "functions/sine_kernel.h"

static const f32 g_one = 1.0f;

/* The angle is in radians; NaN for an infinite one. */
f32 Cosine(f32 x)
{
    f32 parts[2];
    s32 quadrant;
    s32 magnitude;

    FLOAT_TO_BITS(magnitude, x);
    magnitude &= FLOAT_ABS_MASK;

    if (magnitude <= FLOAT_QUARTER_PI_BITS) {
        return CosineKernel(x, 0.0f);
    }
    if (magnitude > FLOAT_MAX_BITS) {
        return x - x;
    }
    quadrant = ReduceByHalfPi(x, parts);
    switch (quadrant & 3) {
    case 0:
        return CosineKernel(parts[0], parts[1]);
    case 1:
        return -SineKernel(1, parts[0], parts[1]);
    case 2:
        return -CosineKernel(parts[0], parts[1]);
    default:
        return SineKernel(1, parts[0], parts[1]);
    }
}
