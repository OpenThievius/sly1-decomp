/* SPDX-License-Identifier: CC0-1.0 */
/* The absolute value of a float. One of the math library's files, built as C by the Linux cc1 of
 * 2.9-ee-991111-01 (config/cflags.tsv, docs/TOOLCHAIN.md). */
#include "common.h"
#include "float_bits.h"
#include "functions/absolute_value.h"

/* The absolute value of a float: clears the sign bit. */
f32 AbsoluteValue(f32 x)
{
    s32 bits;

    FLOAT_TO_BITS(bits, x);
    bits &= FLOAT_ABS_MASK;
    BITS_TO_FLOAT(x, bits);
    return x;
}
