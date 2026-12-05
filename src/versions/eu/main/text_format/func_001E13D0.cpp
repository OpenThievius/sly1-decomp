// SPDX-License-Identifier: CC0-1.0
// PAL reads the table byte unsigned (lbu).
// Gives the character of the decimal digit of the value at position b (a is the value's decimal
// exponent): '0' outside the 15 digits that follow the first, else the value scaled by 10^-b,
// truncated, modulo 10.
u8 GetDecimalDigit(double self0, s32 a, s32 b)
{
    double self = self0;
    s32 idx;
    if (a < b || a - 15 >= b) {
        idx = 0;
    } else {
        f32 t = Power(10.0f, (f32)(-b));
        double p = MultiplyDoubles(self, ConvertFloatToDouble(t));
        self = TruncateDouble(p);
        p = TruncateDouble(MultiplyDoubles(self, 0.1));
        p = MultiplyDoubles(p, 10.0);
        idx = ConvertDoubleToS32(SubtractDoubles(self, p));
    }
    return ((u8*)&g_hexDigits)[idx];
}
