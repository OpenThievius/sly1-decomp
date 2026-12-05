/* SPDX-License-Identifier: CC0-1.0 */
/* A double converted to an unsigned 64-bit integer, one of the toolchain runtime's conversion
 * files, each its own object in retail. C, built by the Linux cc1 of 2.9-ee-991111
 * (config/cflags.tsv, docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"

typedef unsigned long long u64_t;
typedef long long s64_t;

u32 ConvertDoubleToU32(double a);
double ConvertS64ToDouble(s64_t x);

/* A double converted to an unsigned 64-bit integer: 0 for a negative; otherwise the high word
 * from a / 2^32, then the remainder corrected in a second step through ConvertS64ToDouble, so the
 * result is exact for large values. */
u64_t ConvertDoubleToU64(double a)
{
    double highPart;
    u64_t result;

    if (a < 0)
        return 0;
    result = ConvertDoubleToU32(a * (1.0 / 4294967296.0));
    result <<= 32;
    /* The high word back as a double (halved and doubled when its top bit is set, as the signed
     * conversion needs), then the rest of a added or taken off. */
    if ((s64_t)result >= 0) {
        highPart = ConvertS64ToDouble(result);
    } else {
        highPart = ConvertS64ToDouble((result & 1) | (result >> 1));
        highPart = highPart + highPart;
    }
    a -= highPart;
    if (a < 0)
        result -= ConvertDoubleToU32(-a);
    else
        result += ConvertDoubleToU32(a);
    return result;
}
