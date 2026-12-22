/* SPDX-License-Identifier: CC0-1.0 */
/* Whether a float is a NaN (isnanf). */
#include "common.h"
#include "float_bits.h"
#include "functions/is_not_a_number.h"

s32 IsNotANumber(f32 x)
{
    s32 bits;

    FLOAT_TO_BITS(bits, x);
    bits &= FLOAT_ABS_MASK;
    bits = FLOAT_INFINITY_BITS - bits;
    return (u32)bits >> 31;
}
