/* SPDX-License-Identifier: CC0-1.0 */
/* Whether a float is finite. One of the math library's files, built as C by the Linux cc1 of
 * 2.9-ee-991111-01 (config/cflags.tsv, docs/TOOLCHAIN.md). */
#include "common.h"
#include "float_bits.h"
#include "functions/is_finite.h"

/* 1 if the float is neither infinity nor NaN, else 0 (an exponent test on the bits). */
s32 IsFinite(f32 x)
{
    s32 bits;

    FLOAT_TO_BITS(bits, x);
    return (u32)((bits & FLOAT_ABS_MASK) - FLOAT_INFINITY_BITS) >> 31;
}
