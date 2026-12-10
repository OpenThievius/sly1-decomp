/* SPDX-License-Identifier: CC0-1.0 */
/* Whether a float is finite. One of the math library's files, each its own object in retail
 * (layout/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

/* 1 if the float is neither infinity nor NaN, else 0 (an exponent test on the bits). */
s32 IsFinite(f32 x)
{
    s32 bits;

    FLOAT_TO_BITS(bits, x);
    return (u32)((bits & FLOAT_ABS_MASK) - FLOAT_INFINITY_BITS) >> 31;
}
