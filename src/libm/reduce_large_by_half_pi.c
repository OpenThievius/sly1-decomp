/* SPDX-License-Identifier: CC0-1.0 */
/* The reduction of a large angle by multiples of pi/2. */
#include "common.h"
#include "functions/reduce_large_by_half_pi.h"
#include "functions/round_down.h"
#include "functions/scale_by_power_of_two.h"

/* How many digits of 2/pi past the first the product needs. */
static const s32 g_termsForPrecision[] = { 4, 7, 9 };

/* pi/2 in parts of 8 bits or so. */
static const f32 g_halfPiParts[] = {
    1.5703125000e+00f, 4.5776367188e-04f, 2.5987625122e-05f, 7.5437128544e-08f,
    6.0026650317e-11f, 7.3896444519e-13f, 5.3845816694e-15f, 5.6378512969e-18f,
    8.3009228831e-20f, 3.2756352257e-22f, 6.3331015649e-25f,
};

static const f32 g_zero = 0.0f;
static const f32 g_one = 1.0f;
static const f32 g_digitBase = 2.5600000000e+02f;
static const f32 g_invDigitBase = 3.9062500000e-03f;

/* ReduceByHalfPi for an angle given as digits of 8 bits, the first scaled by 2^exponent: it multiplies
 * them by the digits of 2/pi that matter to the result, and then by pi/2. precision is the number of parts
 * less one. Returns the number of multiples taken off, modulo 8. */
s32 ReduceLargeByHalfPi(f32* digits, f32* parts, s32 exponent, s32 digitCount, s32 precision, const s32* twoOverPi)
{
    s32 lastTerm, lastDigit, firstIndex, termCount, carry, quadrant, productDigits[20], i, j, k, limit, digitExp, roundState;
    f32 value, sum, tableDigits[20], products[20], terms[20];

    /* The first digit of 2/pi that matters, and the exponent of the product's lowest digit. */
    firstIndex = (exponent - 3) / 8;
    if (firstIndex < 0) {
        firstIndex = 0;
    }
    digitExp = exponent - 8 * (firstIndex + 1);

    termCount = g_termsForPrecision[precision];

    lastDigit = digitCount - 1;
    j = firstIndex - lastDigit;
    limit = lastDigit + termCount;
    for (i = 0; i <= limit; i++, j++) {
        tableDigits[i] = (j < 0) ? g_zero : (f32)twoOverPi[j];
    }

    /* The product, each term the sum of what falls on one digit. */
    for (i = 0; i <= termCount; i++) {
        for (j = 0, sum = g_zero; j <= lastDigit; j++) {
            sum += digits[j] * tableDigits[lastDigit + i - j];
        }
        terms[i] = sum;
    }

    lastTerm = termCount;
recompute:
    /* The terms as digits of 8 bits, the lowest first, with the carry left in value. */
    for (i = 0, j = lastTerm, value = terms[lastTerm]; j > 0; i++, j--) {
        sum = (f32)(s32)(g_invDigitBase * value);
        productDigits[i] = (s32)(value - g_digitBase * sum);
        value = terms[j - 1] + sum;
    }

    /* The integer part, modulo 8, is the number of multiples; value keeps the fraction. */
    value = ScaleByPowerOfTwo(value, digitExp);
    value -= 8.0f * RoundDown(value * 0.125f);
    quadrant = (s32)value;
    value -= (f32)quadrant;
    /* Whether the fraction is a half or more. */
    roundState = 0;
    if (digitExp > 0) {
        i = productDigits[lastTerm - 1] >> (8 - digitExp);
        quadrant += i;
        productDigits[lastTerm - 1] -= i << (8 - digitExp);
        roundState = productDigits[lastTerm - 1] >> (7 - digitExp);
    } else if (digitExp == 0) {
        roundState = productDigits[lastTerm - 1] >> 8;
    } else if (value >= 0.5f) {
        roundState = 2;
    }

    /* If it is, one more multiple is taken off: the fraction becomes 1 minus itself. */
    if (roundState > 0) {
        quadrant++;
        carry = 0;
        for (i = 0; i < lastTerm; i++) {
            j = productDigits[i];
            if (carry == 0) {
                if (j != 0) {
                    carry = 1;
                    productDigits[i] = 0x100 - j;
                }
            } else {
                productDigits[i] = 0xFF - j;
            }
        }
        /* The point can be inside the top digit. */
        if (digitExp > 0) {
            switch (digitExp) {
            case 1:
                productDigits[lastTerm - 1] &= 0x7F;
                break;
            case 2:
                productDigits[lastTerm - 1] &= 0x3F;
                break;
            }
        }
        if (roundState == 2) {
            value = g_one - value;
            if (carry != 0) {
                value -= ScaleByPowerOfTwo(g_one, digitExp);
            }
        }
    }

    /* When the fraction is zero so far, the product needs more digits of 2/pi. */
    if (value == g_zero) {
        j = 0;
        for (i = lastTerm - 1; i >= termCount; i--) {
            j |= productDigits[i];
        }
        if (j == 0) {
            for (k = 1; productDigits[termCount - k] == 0; k++) {
            }
            for (i = lastTerm + 1; i <= lastTerm + k; i++) {
                tableDigits[lastDigit + i] = (f32)twoOverPi[firstIndex + i];
                for (j = 0, sum = g_zero; j <= lastDigit; j++) {
                    sum += digits[j] * tableDigits[lastDigit + i - j];
                }
                terms[i] = sum;
            }
            lastTerm += k;
            goto recompute;
        }
    }

    /* Drop the leading zeros, or put what value holds in front as one or two digits. */
    if (value == g_zero) {
        lastTerm -= 1;
        digitExp -= 8;
        while (productDigits[lastTerm] == 0) {
            lastTerm--;
            digitExp -= 8;
        }
    } else {
        value = ScaleByPowerOfTwo(value, -digitExp);
        if (value >= g_digitBase) {
            sum = (f32)(s32)(g_invDigitBase * value);
            productDigits[lastTerm] = (s32)(value - g_digitBase * sum);
            lastTerm += 1;
            digitExp += 8;
            productDigits[lastTerm] = (s32)sum;
        } else {
            productDigits[lastTerm] = (s32)value;
        }
    }

    /* The digits as floats. */
    sum = ScaleByPowerOfTwo(g_one, digitExp);
    for (i = lastTerm; i >= 0; i--) {
        terms[i] = sum * (f32)productDigits[i];
        sum *= g_invDigitBase;
    }

    /* Times pi/2. */
    for (i = lastTerm; i >= 0; i--) {
        for (sum = g_zero, k = 0; k <= termCount && k <= lastTerm - i; k++) {
            sum += g_halfPiParts[k] * terms[i + k];
        }
        products[lastTerm - i] = sum;
    }

    /* The sum in as many parts as asked for, negative when one more multiple was taken off. */
    switch (precision) {
    case 0:
        sum = g_zero;
        for (i = lastTerm; i >= 0; i--) {
            sum += products[i];
        }
        parts[0] = (roundState == 0) ? sum : -sum;
        break;
    case 1:
    case 2:
        sum = g_zero;
        for (i = lastTerm; i >= 0; i--) {
            sum += products[i];
        }
        parts[0] = (roundState == 0) ? sum : -sum;
        sum = products[0] - sum;
        for (i = 1; i <= lastTerm; i++) {
            sum += products[i];
        }
        parts[1] = (roundState == 0) ? sum : -sum;
        break;
    case 3:
        for (i = lastTerm; i > 0; i--) {
            sum = products[i - 1] + products[i];
            products[i] += products[i - 1] - sum;
            products[i - 1] = sum;
        }
        for (i = lastTerm; i > 1; i--) {
            sum = products[i - 1] + products[i];
            products[i] += products[i - 1] - sum;
            products[i - 1] = sum;
        }
        for (sum = g_zero, i = lastTerm; i >= 2; i--) {
            sum += products[i];
        }
        if (roundState == 0) {
            parts[0] = products[0];
            parts[1] = products[1];
            parts[2] = sum;
        } else {
            parts[0] = -products[0];
            parts[1] = -products[1];
            parts[2] = -sum;
        }
        break;
    }
    return quadrant & 7;
}
