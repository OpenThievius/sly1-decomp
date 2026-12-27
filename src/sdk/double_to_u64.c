/* SPDX-License-Identifier: CC0-1.0 */
/* The runtime's conversion of a double to an unsigned 64-bit integer. */
#include "common.h"

#define TWO_TO_32 4294967296.0

/* 0 for a negative number. The high word is converted first, and then what it leaves of the number,
 * which can be negative, as the high word was rounded. */
u64 ConvertDoubleToU64(double a)
{
    double highPart;
    u64 result;

    if (a < 0) {
        return 0;
    }
    result = (u32)(a * (1.0 / TWO_TO_32));
    result <<= 32;
    if ((s64)result >= 0) {
        highPart = (double)(s64)result;
    } else {
        /* Too large for a signed integer: converted by halves. */
        highPart = (double)(s64)((result & 1) | (result >> 1));
        highPart *= 2.0;
    }
    a -= highPart;
    if (a < 0) {
        result -= (u32)-a;
    } else {
        result += (u32)a;
    }
    return result;
}
