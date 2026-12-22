/* SPDX-License-Identifier: CC0-1.0 */
/* The sine of a float (sinf). */
#include "common.h"
#include "float_bits.h"
#include "functions/cosine_kernel.h"
#include "functions/reduce_by_half_pi.h"
#include "functions/sine.h"
#include "functions/sine_kernel.h"

/* The angle is in radians; NaN for an infinite one. */
f32 Sine(f32 angle)
{
    s32 magnitude;
    f32 parts[2];
    s32 quadrant;

    FLOAT_TO_BITS(magnitude, angle);
    magnitude &= FLOAT_ABS_MASK;

    if (magnitude <= FLOAT_QUARTER_PI_BITS) {
        return SineKernel(0, angle, 0.0f);
    }
    if (magnitude > FLOAT_MAX_BITS) {
        return angle - angle;
    }
    quadrant = ReduceByHalfPi(angle, parts);
    switch (quadrant & 3) {
    case 0:
        return SineKernel(1, parts[0], parts[1]);
    case 1:
        return CosineKernel(parts[0], parts[1]);
    case 2:
        return -SineKernel(1, parts[0], parts[1]);
    default:
        return -CosineKernel(parts[0], parts[1]);
    }
}
