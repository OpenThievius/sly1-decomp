// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the text moves 0x310 bytes later in the element, and the text reader is built by a PAL-only
// function that takes a fourth word (func_eu_0015DCB8). PAL never sets the size it hands to
// SetTextLayoutSize: its two floats are read before they are written (they sit in $f20 and $f21).

void InitWideTextReader(PalTextReader* reader, u16* text, Font* font, s32 zero);
void SetTextLayoutVerticalPlacement(void* layout, s32 flag);
void DrawWrappedAlignedText(void* buf, void* out, s32 zero, void* d);

// PAL's layout (PalLayoutBuilder) with PAL's setter of its vertical alignment.
struct PalLetterGlyphLayout : PalLayoutBuilder {
    void SetVerticalPlacement(s32 f) { SetTextLayoutVerticalPlacement(this, f); }
};

// Draws a Mz. Ruby glyph popping up: since it appeared its size follows a parabola from 0 up to
// g_letterGlyphScale (1.3), then down to 1 g_letterPopDuration later, where it stays; times the
// element's scale. Nothing is drawn at size 0.
void DrawLetterGlyphElement(PalScreenElement* self)
{
    PopCurve curve;
    PalTextReader reader;
    PalLetterGlyphLayout layout;
    s32 color;
    f32 width;      // never set: PAL passes whatever $f20 and $f21 hold
    f32 height;
    f32 size = 1.0f;
    curve.start = g_letterGlyphScale;
    curve.none = 0;
    curve.k = (1.0f - g_letterGlyphScale) / (g_letterPopDuration * g_letterPopDuration);
    f32 peakTime = Fpu::Sqrt(g_letterGlyphScale / curve.k);
    f32 age = g_elapsedTime - self->since;
    if (!(peakTime + g_letterPopDuration < age)) {
        f32 sincePeak = age - peakTime;
        size = (curve.floor >? curve.start + sincePeak * (sincePeak * curve.k));
    }
    size *= self->scale;
    if (!(size <= 0.0f)) {
        PushFontScale(self->font, size, size);
        InitWideTextReader(&reader, self->text, self->font, 0);
        s32 colorBits = self->color;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        color = colorBits;
        layout.Color((s32*)&color);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);
        layout.SetVerticalPlacement(TEXT_ALIGN_START);
        DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
