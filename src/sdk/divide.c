/* SPDX-License-Identifier: CC0-1.0 */
/* The runtime's signed 64-bit division. */
#include "divide.h"

/* The quotient, rounded towards zero. */
s64 DivideSigned64(s64 numerator, s64 denominator)
{
    int negative = 0;
    Halves num, den, quotient;

    num.all = numerator;
    den.all = denominator;
    if (num.h.hi < 0) {
        negative = ~negative;
        num.all = Negate64(num.all);
    }
    if (den.h.hi < 0) {
        negative = ~negative;
        den.all = Negate64(den.all);
    }
    quotient.all = DivideWithRemainder(num.all, den.all, NULL);
    if (negative) {
        quotient.all = Negate64(quotient.all);
    }
    return quotient.all;
}
