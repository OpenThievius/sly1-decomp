/* SPDX-License-Identifier: CC0-1.0 */
/* The runtime's unsigned 64-bit remainder. */
#include "divide.h"

u64 RemainderUnsigned64(u64 numerator, u64 denominator)
{
    u64 remainder;

    DivideWithRemainder(numerator, denominator, &remainder);
    return remainder;
}
