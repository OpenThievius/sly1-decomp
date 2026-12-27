/* SPDX-License-Identifier: CC0-1.0 */
/* The runtime's signed 64-bit remainder. */
#include "divide.h"

/* The remainder, with the sign of the numerator. */
s64 RemainderSigned64(s64 numerator, s64 denominator)
{
    int negative = 0;
    Halves num, den;
    u64 remainder;

    num.all = numerator;
    den.all = denominator;
    if (num.h.hi < 0) {
        negative = ~negative;
        num.all = Negate64(num.all);
    }
    if (den.h.hi < 0) {
        den.all = Negate64(den.all);
    }
    DivideWithRemainder(num.all, den.all, &remainder);
    if (negative) {
        remainder = Negate64(remainder);
    }
    return remainder;
}
