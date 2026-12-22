/* SPDX-License-Identifier: CC0-1.0 */
/* The runtime's unsigned 64-bit division. */
#include "divide.h"

u64 DivideUnsigned64(u64 numerator, u64 denominator)
{
    return DivideWithRemainder(numerator, denominator, NULL);
}
