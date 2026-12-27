/* SPDX-License-Identifier: CC0-1.0 */
/* A float with the sign of another (copysignf). */
#include "common.h"
#include "float_bits.h"
#include "functions/copy_sign.h"

/* The magnitude of x with the sign of y. */
f32 CopySign(f32 x, f32 y)
{
    s32 xBits, yBits;

    FLOAT_TO_BITS(xBits, x);
    FLOAT_TO_BITS(yBits, y);
    BITS_TO_FLOAT(x, (xBits & FLOAT_ABS_MASK) | (yBits & FLOAT_SIGN_BIT));
    return x;
}
