/* SPDX-License-Identifier: CC0-1.0 */
/* A signed 64-bit integer converted to a double, one of the toolchain runtime's conversion
 * files. C, built by the Linux cc1 of 2.9-ee-991111 (config/cflags.tsv, docs/TOOLCHAIN.md). */
#include "common.h"
#include "functions/s64_to_double.h"

/* A signed 64-bit integer as a double: the high word times 2^32 plus the unsigned low word, two
 * roundings at most. */
double ConvertS64ToDouble(s64 value)
{
    double result = (s32)(value >> 32);

    // Times 2^32, as two exact steps of 2^16
    result *= 65536.0;
    result *= 65536.0;
    result += (u32)(value & 0xFFFFFFFFLL);
    return result;
}
