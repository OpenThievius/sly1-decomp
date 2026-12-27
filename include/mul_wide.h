/* SPDX-License-Identifier: CC0-1.0 */
/* The whole 64-bit product of two unsigned 32-bit numbers, in two halves, from one multiply. */
#ifndef MUL_WIDE_H
#define MUL_WIDE_H

#define MUL_WIDE(high, low, a, b) \
    __asm__("multu %2,%3" : "=l"(low), "=h"(high) : "d"(a), "d"(b))

#endif
