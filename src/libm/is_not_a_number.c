/* SPDX-License-Identifier: CC0-1.0 */
/* Whether a float is not a number. One of the math library's files, each its own object in retail
 * (layout/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

/* 1 if the float is a NaN (magnitude bits above infinity's), else 0. */
s32 IsNotANumber(f32 x)
{
    s32 bits;

    FLOAT_TO_BITS(bits, x);
    bits &= FLOAT_ABS_MASK;
    bits = FLOAT_INFINITY_BITS - bits;
    return (u32)bits >> 31;
}
