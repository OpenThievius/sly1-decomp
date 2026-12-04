// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawHintGlyphElement: the element's text plus the glyph "L" (D_eu_0024E350) of font 1 on
// top, its size pulsing with the elapsed time (D_eu_00262B68); the layout has a fourth word
// (func_eu_001374E0).
extern f32 D_eu_00262B68;
extern char D_eu_0024E350[];
extern u8 D_eu_00263590[];
void DrawScreenElementText(PalScreenElement* self);
f32 WrapAngle(f32 x);
extern "C" f32 Cosine(f32 x);
f32 MeasureFontString(Font* self, const char* s);
void SetTextLayoutVerticalPlacement(void* out, s32 v);
void DrawFontString(Font *self, const char *str, TextBoxLayout *par, Vec4U *clip, PacketWriter *s);

void DrawHintGlyphElement(PalHintGlyphElement* self)
{
    PalTextBoxLayout out;
    Quad4 tmp;
    Font* font;
    f32 s;
    f32 w;
    f32 h;
    s32 color = (s32)0xFF808080;
    DrawScreenElementText(self);
    f32 half = 0.5f;
    f32 s1 = Cosine(WrapAngle(D_eu_00262B68 * 8.0f)) * half + half;
    font = GetFontById(1);
    s = s1 * 0.1f + 0.5f;
    PushFontScale(font, s, s);
    w = MeasureFontString(font, D_eu_0024E350);
    h = (f32)font->height * font->sy;
    out.Pos(((self->x + 2.0f) + self->w * half) - w * half, ((self->y + 14.0f) + self->h * half) - h * half);
    out.Size(w, h);
    tmp.w[0] = color;
    out.Color(tmp.w);
    out.SetHorizontalAlign(0);
    out.SetVerticalAlign(0);
    SetTextLayoutVerticalPlacement(&out, 0);
    DrawFontString(font, D_eu_0024E350, &out, 0, (PacketWriter*)D_eu_00263590);
    PopFontScale(font);
}
