// SPDX-License-Identifier: CC0-1.0
// The parts of floats and doubles, and the conversions between a float and its bits. The math library (src/libm/),
// which is C, uses the macros FLOAT_TO_BITS and BITS_TO_FLOAT; the game uses GetFloatBits and MakeFloatFromBits.
#ifndef FLOAT_BITS_H
#define FLOAT_BITS_H

#include "common.h"

// A float's fields.
#define FLOAT_SIGN_BIT 0x80000000
#define FLOAT_ABS_MASK 0x7FFFFFFF           // all but the sign
#define FLOAT_EXPONENT_MASK 0x7F800000
#define FLOAT_MANTISSA_MASK 0x007FFFFF
#define FLOAT_MANTISSA_BITS 23
#define FLOAT_EXPONENT_BIAS 127
#define FLOAT_EXPONENT_FIELD_MAX 0xFF       // the exponent field of infinity and NaN
#define FLOAT_MIN_EXPONENT (-126)           // of the smallest normal float
#define FLOAT_HIGH_HALF_MASK 0xFFFFF000     // all but the lower half of the mantissa: products of such floats are exact

// Some floats, as bits.
#define FLOAT_MIN_NORMAL_BITS 0x00800000    // the smallest normal float; also the mantissa's implicit bit
#define FLOAT_HALF_BITS 0x3F000000
#define FLOAT_QUARTER_PI_BITS 0x3F490FD8    // just under pi/4
#define FLOAT_ONE_BITS 0x3F800000
#define FLOAT_TWO_BITS 0x40000000
#define FLOAT_MAX_BITS 0x7F7FFFFF           // the largest finite float
#define FLOAT_INFINITY_BITS 0x7F800000
#define FLOAT_MINUS_ONE_BITS 0xBF800000

// A double's fields, in its high word but for the mantissa's low 32 bits.
#define DOUBLE_HIGH_ABS_MASK 0x7FFFFFFF     // all but the sign
#define DOUBLE_HIGH_MANTISSA_MASK 0xFFFFF
#define DOUBLE_HIGH_MANTISSA_BITS 20
#define DOUBLE_MANTISSA_BITS 52
#define DOUBLE_EXPONENT_BIAS 0x3FF
#define DOUBLE_EXPONENT_FIELD_MAX 0x7FF     // the exponent field of infinity and NaN

typedef union FloatBits {
    f32 f;
    s32 i;
} FloatBits;

// Returns the bits of a float.
static inline s32 GetFloatBits(f32 value)
{
    FloatBits bits;
    bits.f = value;
    return bits.i;
}

// Returns the float that has these bits: BITS_TO_FLOAT as a value.
static inline f32 MakeFloatFromBits(s32 bits)
{
    FloatBits value;
    value.i = bits;
    return value.f;
}

// bits = value's bits
#define FLOAT_TO_BITS(bits, value) \
    do {                           \
        FloatBits fb_;             \
        fb_.f = (value);           \
        (bits) = fb_.i;            \
    } while (0)

// value = the float of bits
#define BITS_TO_FLOAT(value, bits) \
    do {                           \
        FloatBits fb_;             \
        fb_.i = (bits);            \
        (value) = fb_.f;           \
    } while (0)

// head = value without the lower half of its mantissa. bits is a variable to work in.
#define FLOAT_HEAD(head, value, bits)     \
    {                                     \
        FLOAT_TO_BITS(bits, value);       \
        bits &= FLOAT_HIGH_HALF_MASK;     \
        BITS_TO_FLOAT(head, bits);        \
    }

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
