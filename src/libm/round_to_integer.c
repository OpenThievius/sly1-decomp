/* SPDX-License-Identifier: CC0-1.0 */
/* A double rounded to an integer in the current rounding direction, with software double arithmetic. One of the math library's files, each its own object in retail
 * (config/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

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
    exponent = ((high >> 20) & 0x7FF) - 0x3FF;
    /* The integer part within the high word: clear the fraction below one half,
     * keeping a sticky bit, before rounding. */
    if (exponent < 20) {
        if (exponent < 0) {
            if (((high & 0x7FFFFFFF) | low) == 0) return value;
            low |= high & 0xFFFFF;
            high &= 0xFFFE0000;
            high |= ((u32)(low | -low) >> 12) & 0x80000;
            SET_DOUBLE_HIGH(value, high);
            biased = g_roundBias[sign] + value;
            rounded = biased - g_roundBias[sign];
            DOUBLE_HIGH(high, rounded);
            SET_DOUBLE_HIGH(rounded, (high & 0x7FFFFFFF) | (sign << 31));
            return rounded;
        }
        mask = 0xFFFFF >> exponent;
        if (((high & mask) | low) == 0) return value;
        mask >>= 1;
        if (((high & mask) | low) != 0) {
            if (exponent == 19) low = 0x40000000;
            else high = (high & ~mask) | (0x20000 >> exponent);
        }
    /* Already an integer (or an infinity or NaN). */
    } else if (exponent >= 52) {
        if (exponent == 0x400) return value + value;
        return value;
    } else {
        mask = 0xFFFFFFFFu >> (exponent - 20);
        if ((low & mask) == 0) return value;
        mask >>= 1;
        if ((low & mask) != 0) low = (low & ~mask) | (0x40000000 >> (exponent - 20));
    }
    /* Adding and subtracting 2^52 rounds in the current mode. */
    WORDS_TO_DOUBLE(value, high, low);
    biased = g_roundBias[sign] + value;
    return biased - g_roundBias[sign];
}
