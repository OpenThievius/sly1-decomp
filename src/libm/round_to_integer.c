/* SPDX-License-Identifier: CC0-1.0 */
/* A double rounded to an integer in the current rounding direction, with software double
 * arithmetic. One of the math library's files, built as C by the Linux cc1 of 2.9-ee-991111-01
 * (config/cflags.tsv, docs/TOOLCHAIN.md). */
#include "common.h"
#include "float_bits.h"
#include "functions/round_to_integer.h"

static const double g_roundBias[] = { 4.50359962737049600000e+15, -4.50359962737049600000e+15 };

/* The double rounded to the nearest integer, ties to even (rint), by adding and subtracting a
 * bias of 2^52 with the sign of value, after clearing the bits below one half; keeps the sign of a
 * zero result and returns infinities and NaNs unchanged. */
double RoundToInteger(double value)
{
    s32 high, low, exponent, sign;
    u32 mask;
    double biased, rounded;

    DOUBLE_TO_WORDS(high, low, value);
    sign = (u32)high >> 31;
    exponent = ((high >> DOUBLE_HIGH_MANTISSA_BITS) & DOUBLE_EXPONENT_FIELD_MAX) - DOUBLE_EXPONENT_BIAS;
    /* The integer part within the high word: clear the fraction below one half,
     * keeping a sticky bit, before rounding. */
    if (exponent < DOUBLE_HIGH_MANTISSA_BITS) {
        if (exponent < 0) {
            if (((high & DOUBLE_HIGH_ABS_MASK) | low) == 0) return value;
            low |= high & DOUBLE_HIGH_MANTISSA_MASK;
            high &= 0xFFFE0000;
            high |= ((u32)(low | -low) >> 12) & 0x80000;
            SET_DOUBLE_HIGH(value, high);
            biased = g_roundBias[sign] + value;
            rounded = biased - g_roundBias[sign];
            DOUBLE_HIGH(high, rounded);
            SET_DOUBLE_HIGH(rounded, (high & DOUBLE_HIGH_ABS_MASK) | (sign << 31));
            return rounded;
        }
        mask = DOUBLE_HIGH_MANTISSA_MASK >> exponent;
        if (((high & mask) | low) == 0) return value;
        mask >>= 1;
        if (((high & mask) | low) != 0) {
            if (exponent == 19) low = 0x40000000;
            else high = (high & ~mask) | (0x20000 >> exponent);
        }
    /* Already an integer (or an infinity or NaN). */
    } else if (exponent >= DOUBLE_MANTISSA_BITS) {
        if (exponent == DOUBLE_EXPONENT_FIELD_MAX - DOUBLE_EXPONENT_BIAS) return value + value;
        return value;
    } else {
        mask = 0xFFFFFFFFu >> (exponent - DOUBLE_HIGH_MANTISSA_BITS);
        if ((low & mask) == 0) return value;
        mask >>= 1;
        if ((low & mask) != 0) low = (low & ~mask) | (0x40000000 >> (exponent - DOUBLE_HIGH_MANTISSA_BITS));
    }
    /* Adding and subtracting 2^52 rounds in the current mode. */
    WORDS_TO_DOUBLE(value, high, low);
    biased = g_roundBias[sign] + value;
    return biased - g_roundBias[sign];
}
