/* SPDX-License-Identifier: CC0-1.0 */
/* The runtime's 64-bit multiplication. */
#include "mul_wide.h"
#include "halves.h"

/* The low 64 bits of the product, which are the same for signed and unsigned numbers. */
s64 MultiplySigned64(s64 a, s64 b)
{
    Halves aHalves, bHalves, product;

    aHalves.all = a;
    bHalves.all = b;
    MUL_WIDE(product.h.hi, product.h.lo, aHalves.h.lo, bHalves.h.lo);
    product.h.hi += aHalves.h.lo * (u32)bHalves.h.hi + (u32)aHalves.h.hi * bHalves.h.lo;
    return product.all;
}
