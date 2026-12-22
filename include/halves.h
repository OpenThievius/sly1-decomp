/* SPDX-License-Identifier: CC0-1.0 */
/* A 64-bit integer as its two 32-bit halves, for the runtime's 64-bit multiply and divide
 * (src/sdk/multiply.c, include/divide.h). */
#ifndef HALVES_H
#define HALVES_H

#include "common.h"

typedef union Halves {
    s64 all;
    struct {
        u32 lo;
        s32 hi;
    } h;
} Halves;

#endif
