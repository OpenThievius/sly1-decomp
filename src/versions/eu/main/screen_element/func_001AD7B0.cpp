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
    PalTextBoxLayout layout;
    Quad4 color;
    Font* font;
    f32 glyphScale;
    f32 width;
    f32 height;
    s32 grey = (s32)TEXT_COLOR_NO_TINT;
    DrawScreenElementText(self);
    f32 half = 0.5f;
    f32 pulse = Cosine(WrapAngle(D_eu_00262B68 * 8.0f)) * half + half;
    font = GetFontById(FONT_ID_ICONS);
    glyphScale = pulse * 0.1f + 0.5f;
    PushFontScale(font, glyphScale, glyphScale);
    width = MeasureFontString(font, D_eu_0024E350);
    height = (f32)font->height * font->sy;
    layout.Pos(((self->x + 2.0f) + self->w * half) - width * half, ((self->y + 14.0f) + self->h * half) - height * half);
    layout.Size(width, height);
    color.w[0] = grey;
    layout.Color(color.w);
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
    SetTextLayoutVerticalPlacement(&layout, 0);
    DrawFontString(font, D_eu_0024E350, &layout, 0, (PacketWriter*)D_eu_00263590);
    PopFontScale(font);
}
