/* SPDX-License-Identifier: CC0-1.0 */
/* The 64-bit product (__muldi3 in config/us/libcalls.tsv), its own object in retail. C, built
 * by the Linux cc1 of 2.9-ee-991111 (config/cflags.tsv, docs/TOOLCHAIN.md): the compiler issues
 * the second cross product as mult1, to the EE's second pipeline. The low halves multiply with
 * MUL_WIDE (include/mul_wide.h), as the division files do. Written for this project from
 * retail's code. */
#include "mul_wide.h"

typedef unsigned int u32;
typedef int s32;
typedef long long s64;

typedef union {
    s64 all;
    struct {
        u32 lo;
        s32 hi;
    } h;
} Halves;

/* 64-bit product (the compiler's __muldi3): the full 64-bit product of the two low words plus the
 * two cross products added into the high word. */
s64 func_001FE890(s64 a, s64 b)
{
    Halves aHalves, bHalves, product;

    aHalves.all = a;
    bHalves.all = b;
    MUL_WIDE(product.h.hi, product.h.lo, aHalves.h.lo, bHalves.h.lo);
    product.h.hi += (u32)aHalves.h.lo * (u32)bHalves.h.hi + (u32)aHalves.h.hi * (u32)bHalves.h.lo;
    return product.all;
}
