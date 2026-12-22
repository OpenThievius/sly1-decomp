/* SPDX-License-Identifier: CC0-1.0 */
/* The kinds of number a floating-point value can be, as the software floating point tells them apart
 * when it takes one apart (src/sdk/soft_float.c and soft_float_single.c). C. */
#ifndef FLOAT_CLASS_H
#define FLOAT_CLASS_H

enum FloatClass {
    FLOAT_CLASS_SNAN = 0,     /* signaling NaN */
    FLOAT_CLASS_QNAN = 1,     /* quiet NaN */
    FLOAT_CLASS_ZERO = 2,     /* denormals too */
    FLOAT_CLASS_NUMBER = 3,   /* finite, non-zero */
    FLOAT_CLASS_INFINITY = 4
};

#endif
