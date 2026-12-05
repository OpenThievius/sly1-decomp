/* SPDX-License-Identifier: CC0-1.0 */
/* The natural logarithm of a float (the kernel, unchecked). One of the math library's files, each its own object in retail
 * (config/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "float_bits.h"

/* A float's bit fields and the patterns of a few values. */
#define FLOAT_ABS_MASK 0x7fffffff          /* everything but the sign */
#define FLOAT_INFINITY_BITS 0x7f800000
#define FLOAT_ONE_BITS 0x3f800000
#define FLOAT_MANTISSA_MASK 0x007fffff
#define FLOAT_MIN_NORMAL_BITS 0x00800000   /* the smallest normal float, the exponent's lowest bit */
#define FLOAT_MANTISSA_BITS 23             /* the exponent's shift */
#define FLOAT_EXPONENT_BIAS 127

static const f32 g_ln2Head = 6.9313812256e-01f;
static const f32 g_ln2Tail = 9.0580006145e-06f;
static const f32 g_scaleUp = 3.355443200e+07f;
static const f32 g_logS2 = 6.6666668653e-01f;
static const f32 g_logS4 = 4.0000000596e-01f;
static const f32 g_logS6 = 2.8571429849e-01f;
static const f32 g_logS8 = 2.2222198546e-01f;
static const f32 g_logS10 = 1.8183572590e-01f;
static const f32 g_logS12 = 1.5313838422e-01f;
static const f32 g_logS14 = 1.4798198640e-01f;
static const f32 g_zero = 0.0f;

/* Unchecked natural logarithm: splits x into exponent and mantissa near 1, uses a series in f /
 * (2 + f) and adds the exponent times ln 2 (head and tail parts); -infinity for 0, NaN for a
 * negative, x + x for infinity and NaN. */
f32 LogarithmKernel(f32 x)
{
    s32 bits, halved, aboveLower, belowUpper;
    s32 exponent = 0;
    f32 frac, halfFrac2, ratio, ratio2, poly, ratio4, evenTerms, oddTerms, exponentF;

    /* Zero, a negative, and a denormal (scaled up by 2^25 first). */
    FLOAT_TO_BITS(bits, x);
    if (bits < FLOAT_MIN_NORMAL_BITS) {
        if ((bits & FLOAT_ABS_MASK) == 0) {
            return -g_scaleUp / g_zero;
        }
        if (bits < 0) {
            return (x - x) / g_zero;
        }
        exponent -= 25;
        x *= g_scaleUp;
        FLOAT_TO_BITS(bits, x);
    }
    if (bits >= FLOAT_INFINITY_BITS) {
        return x + x;
    }
    /* x = 2^exponent times a mantissa in [sqrt(2)/2, sqrt(2)); f is the mantissa less 1. Adding
     * 0x4AFB20 carries into the exponent's lowest bit when the mantissa is sqrt(2) or more:
     * then the mantissa is halved (exponent bits of 0.5) and the exponent goes up by one. */
    exponent += (bits >> FLOAT_MANTISSA_BITS) - FLOAT_EXPONENT_BIAS;
    bits &= FLOAT_MANTISSA_MASK;
    halved = (bits + (0x95F64 << 3)) & FLOAT_MIN_NORMAL_BITS;
    BITS_TO_FLOAT(x, bits | (halved ^ FLOAT_ONE_BITS));
    exponent += (halved >> FLOAT_MANTISSA_BITS);
    frac = x - 1.0f;
    /* Tiny f: a short series. */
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
    /* Otherwise the series in s = f / (2 + f), its even and odd powers apart; for a mantissa
     * between about 1.38 and 1.42 (bits 0x30A3D0 to 0x35C288, both differences non-negative)
     * the f^2 / 2 term is taken apart for precision. */
    ratio = frac / (2.0f + frac);
    exponentF = (f32)exponent;
    ratio2 = ratio * ratio;
    aboveLower = bits - (0x6147A << 3);
    ratio4 = ratio2 * ratio2;
    belowUpper = (0x6B851 << 3) - bits;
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
