// SPDX-License-Identifier: CC0-1.0
// PAL reads the table byte unsigned (lbu).
// Gives the character of value's decimal digit at the given place (the power of ten it counts),
// valueExponent being value's decimal exponent: '0' outside the 15 places that follow the first
// digit, else value scaled by 10^-place, truncated, modulo 10.
u8 GetDecimalDigit(double value, s32 valueExponent, s32 place)
{
    double scaled = value;
    s32 digit;
    if (valueExponent < place || valueExponent - 15 >= place) {
        digit = 0;
    } else {
        f32 scale = Power(10.0f, (f32)(-place));
        double product = MultiplyDoubles(scaled, ConvertFloatToDouble(scale));
        scaled = TruncateDouble(product);
        // scaled - floor(scaled / 10) * 10
        product = TruncateDouble(MultiplyDoubles(scaled, 0.1));
        product = MultiplyDoubles(product, 10.0);
        digit = ConvertDoubleToS32(SubtractDoubles(scaled, product));
    }
    return ((u8*)&g_hexDigits)[digit];
}
