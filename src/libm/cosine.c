/* SPDX-License-Identifier: CC0-1.0 */
/* The cosine of a float, reduced to the kernels. One of the math library's files, each its own object in retail
 * (layout/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

s32 ReduceByHalfPi(f32 x, f32* parts);
f32 CosineKernel(f32 x, f32 y);
f32 SineKernel(s32 hasTail, f32 x, f32 y);

/* Just under pi/4: below it the kernels take the angle as it is. */
#define TRIG_UNREDUCED_LIMIT_BITS 0x3F490FD8

static const f32 g_one = 1.0f;

/* Cosine of a float in radians: reduces by multiples of pi/2 (ReduceByHalfPi) and picks the
 * cosine or sine kernel and the sign from the quadrant; returns NaN for infinities and NaNs. */
f32 Cosine(f32 x)
{
    f32 parts[2];
    s32 quadrant;
    s32 magnitude;

    FLOAT_TO_BITS(magnitude, x);
    magnitude = magnitude & FLOAT_ABS_MASK;

    /* |x| up to about pi/4 needs no reduction; infinity and NaN give NaN. */
    if (magnitude <= TRIG_UNREDUCED_LIMIT_BITS) {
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
