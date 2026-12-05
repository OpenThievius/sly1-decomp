/* SPDX-License-Identifier: CC0-1.0 */
/* A signed 64-bit integer converted to a float, rounded once, one of the toolchain runtime's
 * conversion files, each its own object in retail. C, built by the Linux cc1 of 2.9-ee-991111
 * (config/cflags.tsv, docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"

typedef long long s64_t;
typedef unsigned long long u64_t;

/* The magnitudes a double holds exactly: below 2^53. */
#define S64_EXACT_IN_DOUBLE 0x1FFFFFFFFFFFFFLL
/* The 11 low bits a double drops from a larger value, and the sticky bit just above them. */
#define S64_DROPPED_BITS 0x7FF
#define S64_STICKY_BIT 0x800

/* A signed 64-bit integer as a float, rounded once: a value of 2^53 or more in magnitude loses
 * its 11 low bits in the double, so when any of them is set it first sets the sticky bit above
 * them, keeping the double step and the final narrowing from rounding twice. The double is
 * built from the high word times 2^32 (two steps of 65536) plus the unsigned low word. */
f32 ConvertS64ToFloat(s64_t value)
{
    double result;

    if ((u64_t)(value + S64_EXACT_IN_DOUBLE) > (u64_t)(2 * S64_EXACT_IN_DOUBLE)) {
        if ((s32)value & S64_DROPPED_BITS)
            value |= S64_STICKY_BIT;
    }
    result = (s32)(value >> 32);
    result *= 65536.0;
    result *= 65536.0;
    result += (u32)(value & 0xFFFFFFFFLL);
    return (f32)result;
}
