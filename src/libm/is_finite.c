/* SPDX-License-Identifier: CC0-1.0 */
/* Whether a float is finite (finitef). */
#include "common.h"
#include "float_bits.h"
#include "functions/is_finite.h"

s32 IsFinite(f32 x)
{
    s32 bits;

    FLOAT_TO_BITS(bits, x);
    return (u32)((bits & FLOAT_ABS_MASK) - FLOAT_INFINITY_BITS) >> 31;
}
