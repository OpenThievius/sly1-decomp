/* SPDX-License-Identifier: CC0-1.0 */
/* The tangent of a float, reduced to its kernel. One of the math library's files, each its own object in retail
 * (layout/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

s32 ReduceByHalfPi(f32 x, f32* parts);
f32 TangentKernel(f32 x, f32 y, s32 sign);

/* pi/4: up to it the kernel takes the angle as it is. */
#define TANGENT_UNREDUCED_LIMIT_BITS 0x3F490FDA

/* Tangent of a float in radians: reduces by multiples of pi/2 (ReduceByHalfPi) and calls
 * TangentKernel with a sign that flips (cotangent form) on odd quadrants; NaN for infinities and
 * NaNs. */
f32 Tangent(f32 x)
{
    f32 parts[2];
    s32 magnitude;
    s32 quadrant;

    FLOAT_TO_BITS(magnitude, x);
    magnitude &= FLOAT_ABS_MASK;
    /* |x| up to about pi/4 needs no reduction; infinity and NaN give NaN. */
    if (magnitude <= TANGENT_UNREDUCED_LIMIT_BITS) {
        return TangentKernel(x, 0.0f, 1);
    }
    if (magnitude > FLOAT_MAX_BITS) {
        return x - x;
    }
    quadrant = ReduceByHalfPi(x, parts);
    return TangentKernel(parts[0], parts[1], 1 - ((quadrant & 1) << 1));
}
