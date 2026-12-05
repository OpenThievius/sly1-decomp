// SPDX-License-Identifier: CC0-1.0
// PAL: the trailing '0' and '.' are read as unsigned bytes.

// Writes the digits of a float conversion (e, f or g, per spec) into buf, rounding by adding half a
// unit of the last digit, and returns the length. Gives "(nan)" or "(inf)" for those values. For g
// it picks exponent form when the exponent is below -4 or at least the precision and strips
// trailing zeros.
s32 FormatFloatDigits(char* buf, s32 capacity, FormatSpec* spec, double value)
{
    DoubleBits bits;
    bits.d = value;
    // Infinity and NaN
    if ((bits.u & DOUBLE_EXPONENT_MASK) == DOUBLE_EXPONENT_MASK) {
        const char* name = (bits.u & DOUBLE_MANTISSA_MASK) ? "(nan)" : "(inf)";
        CopyString(buf, (char*)name);
        return GetStringLength(buf);
    }
    char* out = buf;
    // Exponent form for e, and for g when the exponent is out of the precision's range
    s32 exponent = GetDecimalExponent(value);
    s32 exponentForm = spec->conv == 'e';
    if (spec->conv == 'g') {
        if (exponent < -4 || exponent >= spec->prec) {
            exponentForm = 1;
            spec->prec = spec->prec - 1;
        }
    }
    s32 firstPlace = 0;
    if (exponentForm) firstPlace = exponent;
    s32 precision = spec->prec;
    // Round by half a unit of the last digit kept, which may carry the exponent up (retail
    // computes the new exponent twice; one call compared with its result compiles differently)
    f32 lastUnit = Power(10.0f, (f32)(firstPlace - precision));
    double rounded = AddDoubles(value, MultiplyDoubles(ConvertFloatToDouble(lastUnit), 0.5));
    s32 roundedExponent = GetDecimalExponent(rounded);
    if (exponent < GetDecimalExponent(rounded)) exponent = roundedExponent;
    s32 count, place;
    // The digits before the point: one in exponent form, else the integer part
    if (exponentForm) {
        count = 1;
        place = exponent;
    } else if (exponent >= 0) {
        place = exponent;
        count = exponent + 1;
    } else {
        count = 1;
        place = 0;
    }
    while (count-- > 0) {
        *out++ = GetDecimalDigit(rounded, exponent, place--);
    }
    // The point and the precision's digits (g strips trailing zeros and a bare point)
    if (spec->noprec == 0) {
        *out++ = '.';
        count = spec->prec;
        while (count-- > 0) {
            *out++ = GetDecimalDigit(rounded, exponent, place--);
        }
        if (spec->conv == 'g' && buf < out) {
            while (buf < out && ((u8*)out)[-1] == '0') out--;
            if (buf < out && ((u8*)out)[-1] == '.') out--;
        }
    }
    // The exponent: e, its sign and three digits
    if (exponentForm) {
        *out++ = 'e';
        if (exponent < 0) {
            *out++ = '-';
            exponent = -exponent;
        } else {
            *out++ = '+';
        }
        s32 divisor = (s32)Power(10.0f, 2.0f);
        for (s32 digitsLeft = 2; digitsLeft >= 0; digitsLeft--) {
            *out++ = g_hexDigits[exponent / divisor];
            exponent = (exponent % divisor) * 10;
        }
    }
    return out - buf;
}
