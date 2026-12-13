/* SPDX-License-Identifier: CC0-1.0 */
/* What a floating-point number taken apart holds, as the toolchain runtime's software floating
 * point classes it, single (src/sdk/soft_float_single.c) and double precision (soft_float.c), which
 * pass the class to each other's packing entries (PackFloatFromParts, PackDoubleFromParts). C, for
 * cc1 (docs/TOOLCHAIN.md). Written for this project from the game's code. */
#ifndef FLOAT_CLASS_H
#define FLOAT_CLASS_H

enum FloatClass {
    FLOAT_CLASS_SNAN = 0,     /* signaling NaN */
    FLOAT_CLASS_QNAN = 1,     /* quiet NaN */
    FLOAT_CLASS_ZERO = 2,     /* zero (denormals are read as zero) */
    FLOAT_CLASS_NUMBER = 3,   /* finite, non-zero */
    FLOAT_CLASS_INFINITY = 4
};

#endif
