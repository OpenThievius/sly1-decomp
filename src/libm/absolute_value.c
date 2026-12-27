/* SPDX-License-Identifier: CC0-1.0 */
/* The absolute value of a float (fabsf). */
#include "common.h"
#include "float_bits.h"
#include "functions/absolute_value.h"

f32 AbsoluteValue(f32 x)
{
    s32 bits;

    FLOAT_TO_BITS(bits, x);
    bits &= FLOAT_ABS_MASK;
    BITS_TO_FLOAT(x, bits);
    return x;
}
