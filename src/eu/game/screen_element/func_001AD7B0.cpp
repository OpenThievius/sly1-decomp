// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawReplayPromptElement: the element's text plus the glyph "L" of font 1 on top, its size
// pulsing with the elapsed time; the layout has a fourth word (func_eu_001374E0).
void DrawScreenElementText(PalScreenElement* self);
f32 WrapAngle(f32 x);
extern "C" f32 Cosine(f32 x);
f32 MeasureFontString(Font* self, const char* s);
void SetTextLayoutVerticalPlacement(void* out, s32 v);
void DrawFontString(Font *self, const char *str, TextBoxLayout *par, Vec4U *clip, PacketWriter *s);

void DrawReplayPromptElement(PalReplayPromptElement* self)
{
    PalTextBoxLayout layout;
    Quad4 color;
    s32 gray = (s32)TEXT_COLOR_NO_TINT;
    DrawScreenElementText(self);
    f32 pulse = Cosine(WrapAngle(g_elapsedTime * 8.0f)) * 0.5f + 0.5f;
    Font* font = GetFontById(FONT_ID_ICONS);
    f32 glyphScale = pulse * 0.1f + 0.5f;
    PushFontScale(font, glyphScale, glyphScale);
    f32 width = MeasureFontString(font, "L");
    f32 height = (f32)font->height * font->sy;
    layout.Pos(self->x + 2.0f + self->w * 0.5f - width * 0.5f, self->y + 14.0f + self->h * 0.5f - height * 0.5f);
    layout.Size(width, height);
    color.w[0] = gray;
    layout.Color(color.w);
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
    SetTextLayoutVerticalPlacement(&layout, 0);
    DrawFontString(font, "L", &layout, 0, &g_gsPacketWriter);
    PopFontScale(font);
}
