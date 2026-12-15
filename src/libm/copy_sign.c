/* SPDX-License-Identifier: CC0-1.0 */
/* A float with the magnitude of x and the sign of y. One of the math library's files, built as C
 * by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv, docs/TOOLCHAIN.md). */
#include "common.h"
#include "float_bits.h"
#include "functions/copy_sign.h"

/* A float with the magnitude of x and the sign of y. */
f32 CopySign(f32 x, f32 y)
{
    s32 xBits, yBits;

    FLOAT_TO_BITS(xBits, x);
    FLOAT_TO_BITS(yBits, y);
    BITS_TO_FLOAT(x, (xBits & FLOAT_ABS_MASK) | (yBits & FLOAT_SIGN_BIT));
    return x;
}
