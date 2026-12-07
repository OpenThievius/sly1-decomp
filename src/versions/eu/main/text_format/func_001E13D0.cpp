// SPDX-License-Identifier: CC0-1.0
// PAL reads the digit character as an unsigned byte.
// Gives the character of value's decimal digit at the given place (the power of ten it counts),
// valueExponent being value's decimal exponent: '0' outside the 15 places that follow the first
// digit, else value scaled by 10^-place, truncated, modulo 10.
u8 GetDecimalDigit(double value, s32 valueExponent, s32 place)
{
    s32 digit;
    if (valueExponent < place || valueExponent - 15 >= place) {
        digit = 0;
    } else {
        double scaled = TruncateDouble(MultiplyDoubles(value, ConvertFloatToDouble(Power(10.0f, (f32)(-place)))));
        // scaled - floor(scaled / 10) * 10
        double tens = MultiplyDoubles(TruncateDouble(MultiplyDoubles(scaled, 0.1)), 10.0);
        digit = ConvertDoubleToS32(SubtractDoubles(scaled, tens));
    }
    return g_hexDigits[digit];
}
