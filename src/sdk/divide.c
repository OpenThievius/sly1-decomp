/* SPDX-License-Identifier: CC0-1.0 */
/* The signed quotient (__divdi3 in layout/us/libcalls.tsv). One of the toolchain runtime's
 * division files, each its own object in retail with its own table (include/divide.h). C, built
 * by the Linux cc1 of 2.9-ee-991111 (config/cflags.tsv, docs/TOOLCHAIN.md). Written for this
 * project from retail's code. */
#include "names.h"
#include "divide.h"

/* Signed 64-bit division: divides the magnitudes with divide() and negates the quotient when
 * exactly one operand was negative. Division by zero is not handled here. */
s64 DivideSigned64(s64 numerator, s64 denominator)
{
    int negative = 0;
    Halves num, den, quotient;

    num.all = numerator;
    den.all = denominator;
    if (num.h.hi < 0) {
        negative = ~negative;
        num.all = negate(num.all);
    }
    if (den.h.hi < 0) {
        negative = ~negative;
        den.all = negate(den.all);
    }
    quotient.all = divide(num.all, den.all, NULL);
    if (negative)
        quotient.all = negate(quotient.all);
    return quotient.all;
}
