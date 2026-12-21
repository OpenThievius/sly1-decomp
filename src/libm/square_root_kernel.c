/* SPDX-License-Identifier: CC0-1.0 */
/* The square root of a float, bit by bit (the kernel, unchecked). One of the math library's files,
 * built as C by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv, docs/TOOLCHAIN.md). */
#include "common.h"
#include "float_bits.h"
#include "functions/square_root_kernel.h"

static const f32 g_one = 1.0f;
static const f32 g_tenToMinus30 = 1.0e-30f;

/* Unchecked square root of a float, computed bit by bit on the mantissa (a shift and subtract
 * loop, correctly rounded, no hardware instruction); a signed zero comes back unchanged, NaN for
 * a negative. */
f32 SquareRootKernel(f32 x)
{
    s32 bits, exponent, shift, twiceRoot, root, trial, bit;
    f32 result;

    FLOAT_TO_BITS(bits, x);
    /* Infinity and NaN: x * x + x gives the infinity back and makes a NaN quiet; a negative gives
     * NaN. */
    if ((bits & FLOAT_INFINITY_BITS) == FLOAT_INFINITY_BITS)
        return x * x + x;
    if (bits <= 0) {
        if ((bits & FLOAT_ABS_MASK) == 0)
            return x;
        if (bits < 0)
            return (x - x) / (x - x);
    }
    /* Normalize a denormal, then make the exponent even by doubling the mantissa, so that the root
     * halves it exactly. */
    exponent = bits >> FLOAT_MANTISSA_BITS;
    if (exponent == 0) {
        for (shift = 0; (bits & FLOAT_MIN_NORMAL_BITS) == 0; shift++)
            bits <<= 1;
        exponent -= shift - 1;
    }
    exponent -= FLOAT_EXPONENT_BIAS;
    bits = (bits & FLOAT_MANTISSA_MASK) | FLOAT_MIN_NORMAL_BITS;
    bits <<= exponent & 1;
    bits <<= 1;
    exponent >>= 1;
    /* The root one bit at a time from the top: keep the bit when its square's addition still fits
     * in the remainder. */
    twiceRoot = 0;
    root = 0;
    bit = FLOAT_MIN_NORMAL_BITS << 1;
    while (bit != 0) {
        trial = twiceRoot + bit;
        if (trial <= bits) {
            twiceRoot = trial + bit;
            bits -= trial;
            root += bit;
        }
        bits <<= 1;
        bit = (u32)bit >> 1;
    }
    /* Round with the remainder, then put the halved exponent back. */
    if (bits != 0)
        root += root & 1;
    bits = (root >> 1) + FLOAT_HALF_BITS;
    BITS_TO_FLOAT(result, bits + (exponent << FLOAT_MANTISSA_BITS));
    return result;
}
