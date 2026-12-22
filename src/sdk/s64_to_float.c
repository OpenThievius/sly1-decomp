/* SPDX-License-Identifier: CC0-1.0 */
/* The runtime's conversion of a signed 64-bit integer to a float. */
#include "common.h"
#include "functions/s64_to_float.h"

#define S64_LARGEST_EXACT_IN_DOUBLE 0x1FFFFFFFFFFFFFLL   /* 2^53 - 1 */
#define S64_DROPPED_BITS 0x7FF                          /* the low bits a double drops of a larger number */
#define S64_STICKY_BIT 0x800

/* The conversion goes by way of a double. A number that does not fit one keeps the bits it would lose in
 * the bit above them, so that it is not rounded twice. */
f32 ConvertS64ToFloat(s64 value)
{
    double result;

    if ((u64)(value + S64_LARGEST_EXACT_IN_DOUBLE) > (u64)(2 * S64_LARGEST_EXACT_IN_DOUBLE)) {
        if ((s32)value & S64_DROPPED_BITS) {
            value |= S64_STICKY_BIT;
        }
    }
    result = (s32)(value >> 32);
    /* Times 2^32. */
    result *= 65536.0;
    result *= 65536.0;
    result += (u32)(value & 0xFFFFFFFFLL);
    return (f32)result;
}
