/* SPDX-License-Identifier: CC0-1.0 */
/* The signed remainder (__moddi3 in config/us/libcalls.tsv), with the sign of the dividend. One
 * of the toolchain runtime's division files, each its own object in retail with its own table
 * (include/divide.h). C, built by the Linux cc1 of 2.9-ee-991111 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "names.h"
#include "divide.h"

/* Signed 64-bit remainder: the remainder of the magnitudes from divide(), negated when the
 * dividend is negative, so it takes the dividend's sign. */
s64 RemainderSigned64(s64 numerator, s64 denominator)
{
    int negative = 0;
    Halves num, den;
    u64 remainder;

    num.all = numerator;
    den.all = denominator;
    if (num.h.hi < 0) {
        negative = ~negative;
        num.all = negate(num.all);
    }
    if (den.h.hi < 0)
        den.all = negate(den.all);
    divide(num.all, den.all, &remainder);
    if (negative)
        remainder = negate(remainder);
    return remainder;
}
