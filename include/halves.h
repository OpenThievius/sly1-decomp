/* SPDX-License-Identifier: CC0-1.0 */
/* A 64-bit integer as its two 32-bit halves, as the toolchain runtime's 64-bit multiply
 * (src/sdk/multiply.c) and divisions (include/divide.h) take their operands apart, with the
 * runtime's own integer types: its C, built by cc1, does not include common.h (docs/TOOLCHAIN.md).
 * Written for this project from the game's code. */
#ifndef HALVES_H
#define HALVES_H

typedef unsigned int u32;
typedef int s32;
typedef long long s64;

/* The null pointer, as include/common.h defines it. */
#ifndef NULL
#define NULL 0
#endif

typedef union Halves {
    s64 all;
    struct {
        u32 lo;
        s32 hi;
    } h;
} Halves;

#endif
