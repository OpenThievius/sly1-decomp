/* SPDX-License-Identifier: CC0-1.0 */
/* A double rounded to an integer (rint). */
#include "common.h"
#include "float_bits.h"
#include "functions/round_to_integer.h"

/* 2^52, and for a negative number -2^52. */
static const double g_twoTo52[] = { 4503599627370496.0, -4503599627370496.0 };

/* Rounds to the nearest, ties to even, in the current rounding direction. */
double RoundToInteger(double value)
{
    s32 high, low, exponent, sign;
    u32 mask;
    double biased, rounded;

    DOUBLE_TO_WORDS(high, low, value);
    sign = (u32)high >> 31;
    exponent = ((high >> DOUBLE_HIGH_MANTISSA_BITS) & DOUBLE_EXPONENT_FIELD_MAX) - DOUBLE_EXPONENT_BIAS;
    /* The bits of the fraction below a half become one bit, a quarter, so that they are not lost before
     * the rounding. The fraction starts in the high word, or in the low one. */
    if (exponent < DOUBLE_HIGH_MANTISSA_BITS) {
        if (exponent < 0) {
            if (((high & DOUBLE_HIGH_ABS_MASK) | low) == 0) {
                return value;
            }
            low |= high & DOUBLE_HIGH_MANTISSA_MASK;
            high &= 0xFFFE0000;
            high |= ((u32)(low | -low) >> 12) & 0x80000;
            SET_DOUBLE_HIGH(value, high);
            biased = g_twoTo52[sign] + value;
            rounded = biased - g_twoTo52[sign];
            DOUBLE_HIGH(high, rounded);
            SET_DOUBLE_HIGH(rounded, (high & DOUBLE_HIGH_ABS_MASK) | (sign << 31));
            return rounded;
        }
        mask = DOUBLE_HIGH_MANTISSA_MASK >> exponent;
        if (((high & mask) | low) == 0) {
            return value;
        }
        mask >>= 1;
        if (((high & mask) | low) != 0) {
            if (exponent == 19) {
                low = 0x40000000;
            } else {
                high = (high & ~mask) | (0x20000 >> exponent);
            }
        }
    } else if (exponent >= DOUBLE_MANTISSA_BITS) {
        if (exponent == DOUBLE_EXPONENT_FIELD_MAX - DOUBLE_EXPONENT_BIAS) {
            return value + value;
        }
        return value;
    } else {
        mask = 0xFFFFFFFF >> (exponent - DOUBLE_HIGH_MANTISSA_BITS);
        if ((low & mask) == 0) {
            return value;
        }
        mask >>= 1;
        if ((low & mask) != 0) {
            low = (low & ~mask) | (0x40000000 >> (exponent - DOUBLE_HIGH_MANTISSA_BITS));
        }
    }
    /* A double as large as 2^52 has no fraction: the addition rounds it away. */
    WORDS_TO_DOUBLE(value, high, low);
    biased = g_twoTo52[sign] + value;
    return biased - g_twoTo52[sign];
}
