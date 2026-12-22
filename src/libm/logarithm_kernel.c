/* SPDX-License-Identifier: CC0-1.0 */
/* The natural logarithm of a float, without the report of errors. */
#include "common.h"
#include "float_bits.h"
#include "functions/logarithm_kernel.h"

#define LOG_SQRT2_CARRY 0x4AFB20        /* added to a mantissa, carries into the exponent from sqrt(2) on */
#define LOG_SPLIT_LOWER_BITS 0x30A3D0   /* the mantissa of about 1.38 */
#define LOG_SPLIT_UPPER_BITS 0x35C288   /* the mantissa of about 1.42 */
#define LOG_DENORMAL_SCALE_EXPONENT 25

static const f32 g_ln2Head = 6.9313812256e-01f;
static const f32 g_ln2Tail = 9.0580006145e-06f;
static const f32 g_scaleUp = 3.355443200e+07f;      /* 2^25, for a denormal */
static const f32 g_logS2 = 6.6666668653e-01f;
static const f32 g_logS4 = 4.0000000596e-01f;
static const f32 g_logS6 = 2.8571429849e-01f;
static const f32 g_logS8 = 2.2222198546e-01f;
static const f32 g_logS10 = 1.8183572590e-01f;
static const f32 g_logS12 = 1.5313838422e-01f;
static const f32 g_logS14 = 1.4798198640e-01f;
static const f32 g_zero = 0.0f;

/* Minus infinity for zero, and NaN below. */
f32 LogarithmKernel(f32 x)
{
    s32 bits, halved, aboveLower, belowUpper;
    s32 exponent = 0;
    f32 frac, halfFrac2, ratio, ratio2, poly, ratio4, evenTerms, oddTerms, exponentF;

    FLOAT_TO_BITS(bits, x);
    if (bits < FLOAT_MIN_NORMAL_BITS) {
        if ((bits & FLOAT_ABS_MASK) == 0) {
            return -g_scaleUp / g_zero;
        }
        if (bits < 0) {
            return (x - x) / g_zero;
        }
        exponent -= LOG_DENORMAL_SCALE_EXPONENT;
        x *= g_scaleUp;
        FLOAT_TO_BITS(bits, x);
    }
    if (bits >= FLOAT_INFINITY_BITS) {
        return x + x;
    }
    /* x = 2^exponent times a mantissa from sqrt(2)/2 to sqrt(2): one of sqrt(2) or more is halved. */
    exponent += (bits >> FLOAT_MANTISSA_BITS) - FLOAT_EXPONENT_BIAS;
    bits &= FLOAT_MANTISSA_MASK;
    halved = (bits + LOG_SQRT2_CARRY) & FLOAT_MIN_NORMAL_BITS;
    BITS_TO_FLOAT(x, bits | (halved ^ FLOAT_ONE_BITS));
    exponent += halved >> FLOAT_MANTISSA_BITS;
    frac = x - 1.0f;
    /* Next to 1, a short series. */
    if ((FLOAT_MANTISSA_MASK & (15 + bits)) < 16) {
        if (frac == g_zero) {
            if (exponent == 0) {
                return g_zero;
            }
            exponentF = (f32)exponent;
            return exponentF * g_ln2Head + exponentF * g_ln2Tail;
        }
        poly = frac * frac * (0.5f - 0.33333333333333333f * frac);
        if (exponent == 0) {
            return frac - poly;
        }
        exponentF = (f32)exponent;
        return exponentF * g_ln2Head - ((poly - exponentF * g_ln2Tail) - frac);
    }
    /* The series in frac / (2 + frac), its even and odd terms apart. Between 1.38 and 1.42, frac^2 / 2 is
     * also taken apart, for precision. */
    ratio = frac / (2.0f + frac);
    exponentF = (f32)exponent;
    ratio2 = ratio * ratio;
    aboveLower = bits - LOG_SPLIT_LOWER_BITS;
    ratio4 = ratio2 * ratio2;
    belowUpper = LOG_SPLIT_UPPER_BITS - bits;
    evenTerms = ratio4 * (g_logS4 + ratio4 * (g_logS8 + ratio4 * g_logS12));
    oddTerms = ratio2 * (g_logS2 + ratio4 * (g_logS6 + ratio4 * (g_logS10 + ratio4 * g_logS14)));
    aboveLower |= belowUpper;
    poly = oddTerms + evenTerms;
    if (aboveLower > 0) {
        halfFrac2 = 0.5f * frac * frac;
        if (exponent == 0) {
            return frac - (halfFrac2 - ratio * (halfFrac2 + poly));
        }
        return exponentF * g_ln2Head - ((halfFrac2 - (ratio * (halfFrac2 + poly) + exponentF * g_ln2Tail)) - frac);
    }
    if (exponent == 0) {
        return frac - ratio * (frac - poly);
    }
    return exponentF * g_ln2Head - ((ratio * (frac - poly) - exponentF * g_ln2Tail) - frac);
}
