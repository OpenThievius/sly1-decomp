/* SPDX-License-Identifier: CC0-1.0 */
/* The 64-bit division that the runtime's divisions and remainders share (src/sdk/divide.c, remainder.c,
 * divide_unsigned.c, remainder_unsigned.c), from 32-bit divisions. C. */
#ifndef DIVIDE_H
#define DIVIDE_H

#include "common.h"
#include "halves.h"
#include "mul_wide.h"

/* The number of significant bits of a byte. */
static const u8 g_significantBits[256] = {
    0, 1, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4,
    5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
};

/* (high:low) -= (subHigh:subLow) */
#define SUBTRACT_WIDE(high, low, subHigh, subLow)               \
    do {                                                        \
        u32 difference_ = (low) - (subLow);                     \
        (high) = (high) - (subHigh) - (difference_ > (low));    \
        (low) = difference_;                                    \
    } while (0)

/* The leading zeros of x, which is not 0. */
#define COUNT_LEADING_ZEROS(count, x)                                   \
    do {                                                                \
        u32 shift_;                                                     \
        if (sizeof(u32) * 8 <= 32) {                                    \
            if ((x) < 0x10000) {                                        \
                shift_ = (x) < 0x100 ? 0 : 8;                           \
            } else {                                                    \
                shift_ = (x) < 0x1000000 ? 16 : 24;                     \
            }                                                           \
        } else {                                                        \
            for (shift_ = sizeof(u32) * 8 - 8; shift_ > 0; shift_ -= 8) { \
                if (((x) >> shift_) & 0xFF) {                           \
                    break;                                              \
                }                                                       \
            }                                                           \
        }                                                               \
        (count) = 32 - (g_significantBits[(x) >> shift_] + shift_);     \
    } while (0)

/* quot = (high:low) / den and rem = (high:low) % den, in two digits of 16 bits, each guessed from den's
 * high half and at most two too large. den has its top bit set, and is more than high. */
#define DIVIDE_WIDE(quot, rem, high, low, den)                              \
    do {                                                                    \
        u32 denHigh_, denLow_, digit1_, digit0_, rem1_, rem0_, product_;    \
        denHigh_ = (den) >> 16;                                             \
        denLow_ = (den) & 0xFFFF;                                           \
        digit1_ = (high) / denHigh_;                                        \
        rem1_ = (high) % denHigh_;                                          \
        product_ = digit1_ * denLow_;                                       \
        rem1_ = rem1_ * 0x10000L | (low) >> 16;                             \
        if (rem1_ < product_) {                                             \
            digit1_--;                                                      \
            rem1_ += (den);                                                 \
            if (rem1_ >= (den) && rem1_ < product_) {                       \
                digit1_--;                                                  \
                rem1_ += (den);                                             \
            }                                                               \
        }                                                                   \
        rem1_ -= product_;                                                  \
        digit0_ = rem1_ / denHigh_;                                         \
        rem0_ = rem1_ % denHigh_;                                           \
        product_ = digit0_ * denLow_;                                       \
        rem0_ = rem0_ * 0x10000L | ((low) & 0xFFFF);                        \
        if (rem0_ < product_) {                                             \
            digit0_--;                                                      \
            rem0_ += (den);                                                 \
            if (rem0_ >= (den) && rem0_ < product_) {                       \
                digit0_--;                                                  \
                rem0_ += (den);                                             \
            }                                                               \
        }                                                                   \
        rem0_ -= product_;                                                  \
        (quot) = digit1_ * 0x10000L | digit0_;                              \
        (rem) = rem0_;                                                      \
    } while (0)

static inline s64 Negate64(s64 x)
{
    Halves in, out;

    in.all = x;
    out.h.lo = -in.h.lo;
    out.h.hi = -in.h.hi - (out.h.lo > 0);
    return out.all;
}

/* The quotient. The remainder is written unless `remainder` is NULL. */
static inline u64 DivideWithRemainder(u64 numerator, u64 denominator, u64* remainder)
{
    Halves num, den, rem, quotient;
    u32 denLow, denHigh, numLow, numHigh, numTop;
    u32 quotLow, quotHigh;
    u32 shift, unshift;

    num.all = numerator;
    den.all = denominator;
    denLow = den.h.lo;
    denHigh = den.h.hi;
    numLow = num.h.lo;
    numHigh = num.h.hi;

    if (denHigh == 0) {
        if (denLow > numHigh) {
            COUNT_LEADING_ZEROS(shift, denLow);
            if (shift != 0) {
                denLow <<= shift;
                numHigh = (numHigh << shift) | (numLow >> (32 - shift));
                numLow <<= shift;
            }
            DIVIDE_WIDE(quotLow, numLow, numHigh, numLow, denLow);
            quotHigh = 0;
        } else {
            if (denLow == 0) {
                denLow = 1 / denLow;    /* a division by zero, for its exception */
            }
            COUNT_LEADING_ZEROS(shift, denLow);
            if (shift == 0) {
                numHigh -= denLow;
                quotHigh = 1;
            } else {
                unshift = 32 - shift;
                denLow <<= shift;
                numTop = numHigh >> unshift;
                numHigh = (numHigh << shift) | (numLow >> unshift);
                numLow <<= shift;
                DIVIDE_WIDE(quotHigh, numHigh, numTop, numHigh, denLow);
            }
            DIVIDE_WIDE(quotLow, numLow, numHigh, numLow, denLow);
        }
        if (remainder != NULL) {
            rem.h.lo = numLow >> shift;
            rem.h.hi = 0;
            *remainder = rem.all;
        }
    } else {
        if (denHigh > numHigh) {
            quotLow = 0;
            quotHigh = 0;
            if (remainder != NULL) {
                rem.h.lo = numLow;
                rem.h.hi = numHigh;
                *remainder = rem.all;
            }
        } else {
            COUNT_LEADING_ZEROS(shift, denHigh);
            if (shift == 0) {
                if (numHigh > denHigh || numLow >= denLow) {
                    quotLow = 1;
                    SUBTRACT_WIDE(numHigh, numLow, denHigh, denLow);
                } else {
                    quotLow = 0;
                }
                quotHigh = 0;
                if (remainder != NULL) {
                    rem.h.lo = numLow;
                    rem.h.hi = numHigh;
                    *remainder = rem.all;
                }
            } else {
                u32 productHigh, productLow;

                unshift = 32 - shift;
                denHigh = (denHigh << shift) | (denLow >> unshift);
                denLow <<= shift;
                numTop = numHigh >> unshift;
                numHigh = (numHigh << shift) | (numLow >> unshift);
                numLow <<= shift;
                DIVIDE_WIDE(quotLow, numHigh, numTop, numHigh, denHigh);
                MUL_WIDE(productHigh, productLow, quotLow, denLow);
                if (productHigh > numHigh || (productHigh == numHigh && productLow > numLow)) {
                    quotLow--;
                    SUBTRACT_WIDE(productHigh, productLow, denHigh, denLow);
                }
                quotHigh = 0;
                if (remainder != NULL) {
                    SUBTRACT_WIDE(numHigh, numLow, productHigh, productLow);
                    rem.h.lo = (numHigh << unshift) | (numLow >> shift);
                    rem.h.hi = numHigh >> shift;
                    *remainder = rem.all;
                }
            }
        }
    }

    quotient.h.lo = quotLow;
    quotient.h.hi = quotHigh;
    return quotient.all;
}

#endif
