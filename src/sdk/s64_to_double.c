/* SPDX-License-Identifier: CC0-1.0 */
/* The runtime's conversion of a signed 64-bit integer to a double. */
#include "common.h"
#include "functions/s64_to_double.h"

double ConvertS64ToDouble(s64 value)
{
    double result = (s32)(value >> 32);

    /* Times 2^32. */
    result *= 65536.0;
    result *= 65536.0;
    result += (u32)(value & 0xFFFFFFFFLL);
    return result;
}
