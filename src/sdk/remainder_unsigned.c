/* SPDX-License-Identifier: CC0-1.0 */
/* The unsigned remainder (__umoddi3). One of the toolchain runtime's division files, each with
 * its own table (include/divide.h). C, built by the Linux cc1 of 2.9-ee-991111
 * (config/cflags.tsv, docs/TOOLCHAIN.md). */
#include "divide.h"

/* Unsigned 64-bit remainder: the remainder that divide() leaves. */
u64 RemainderUnsigned64(u64 numerator, u64 denominator)
{
    u64 remainder;

    divide(numerator, denominator, &remainder);
    return remainder;
}
