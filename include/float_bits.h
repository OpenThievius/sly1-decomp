// SPDX-License-Identifier: CC0-1.0
// A float's bits as an integer, a double's two words, and back, and a float's fields as bits, for
// the math library (src/libm/), as macros of the do/while(0) form. Written for this project.
// Only src/libm uses them.
#ifndef FLOAT_BITS_H
#define FLOAT_BITS_H

#include "common.h"

// A float's fields and some values, as its bits.
#define FLOAT_SIGN_BIT 0x80000000
#define FLOAT_ABS_MASK 0x7FFFFFFF           // everything but the sign
#define FLOAT_INFINITY_BITS 0x7F800000
#define FLOAT_ONE_BITS 0x3F800000           // 1.0
#define FLOAT_HALF_BITS 0x3F000000          // 0.5
#define FLOAT_MANTISSA_MASK 0x007FFFFF
#define FLOAT_MIN_NORMAL_BITS 0x00800000    // the smallest normal float, the exponent's lowest bit
#define FLOAT_MANTISSA_BITS 23              // the exponent's shift
#define FLOAT_EXPONENT_BIAS 127
#define FLOAT_HIGH_HALF_MASK 0xFFFFF000     // keeps the top 11 fraction bits: a head whose products are exact
#define FLOAT_EXPONENT_MASK 0x7F800000      // the exponent field
#define FLOAT_EXPONENT_FIELD_MAX 0xFF       // the exponent field of infinity and NaN
#define FLOAT_MAX_BITS 0x7F7FFFFF           // the largest finite float
#define FLOAT_MINUS_ONE_BITS 0xBF800000     // -1.0
#define FLOAT_TWO_BITS 0x40000000           // 2.0
#define FLOAT_MIN_EXPONENT (-126)           // the binary exponent of the smallest normal float

// A double's fields as its high word holds them (the low word holds the mantissa's low 32 bits).
#define DOUBLE_HIGH_ABS_MASK 0x7FFFFFFF     // everything but the sign
#define DOUBLE_HIGH_MANTISSA_MASK 0xFFFFF   // the mantissa's top 20 bits
#define DOUBLE_HIGH_MANTISSA_BITS 20        // the exponent's shift in the high word
#define DOUBLE_MANTISSA_BITS 52
#define DOUBLE_EXPONENT_BIAS 0x3FF
#define DOUBLE_EXPONENT_FIELD_MAX 0x7FF     // the exponent field of infinity and NaN

typedef union FloatBits {
    f32 f;
    s32 i;
} FloatBits;

#define FLOAT_TO_BITS(bits, value) \
    do {                           \
        FloatBits fb_;             \
        fb_.f = (value);           \
        (bits) = fb_.i;            \
    } while (0)

#define BITS_TO_FLOAT(value, bits) \
    do {                           \
        FloatBits fb_;             \
        fb_.i = (bits);            \
        (value) = fb_.f;           \
    } while (0)

typedef union DoubleWords {
    double d;
    struct {
        s32 lo;
        s32 hi;
    } w;
} DoubleWords;

#define DOUBLE_TO_WORDS(high, low, value) \
    do {                                  \
        DoubleWords dw_;                  \
        dw_.d = (value);                  \
        (high) = dw_.w.hi;                \
        (low) = dw_.w.lo;                 \
    } while (0)

#define WORDS_TO_DOUBLE(value, high, low) \
    do {                                  \
        DoubleWords dw_;                  \
        dw_.w.hi = (high);                \
        dw_.w.lo = (low);                 \
        (value) = dw_.d;                  \
    } while (0)

#define DOUBLE_HIGH(high, value) \
    do {                         \
        DoubleWords dw_;         \
        dw_.d = (value);         \
        (high) = dw_.w.hi;       \
    } while (0)

#define SET_DOUBLE_HIGH(value, high) \
    do {                             \
        DoubleWords dw_;             \
        dw_.d = (value);             \
        dw_.w.hi = (high);           \
        (value) = dw_.d;             \
    } while (0)

#endif
