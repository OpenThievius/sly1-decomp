// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawSlidingGlyphElement (US DrawSlidingGlyphElement): the fields moved (+0x310) for a 16-bit text at
// +8, its length by func_eu_001E3018, and the extra func_eu_001374E0 call on the frame's layout.
void DrawScreenElementText(PalScreenElement* self);
s32 GetWideStringLength(u16* text);
void SetTextLayoutVerticalPlacement(void* out, s32 v);

void DrawSlidingGlyphElement(PalScreenElement* self)
{
    PalLayoutBuilder out;
    s32 n;
    s32 i;
    f32 c;
    f32 rest;
    f32 x;
    f32 y;

    switch (self->mode) {
    case 2:
        DrawScreenElementText(self);
        return;
    case 1:
    case 3:
        break;
    default:
        return;
    }
    n = GetWideStringLength(self->text);
    if (n == 0) {
        return;
    }
    // The frame stretches from the hidden x as the blend rises
    x = self->shownX;
    y = self->hiddenX;
    c = ClampFloatSelect::Of(self->blend / (1.0f / (f32)n), 0.0f, 1.0f);
    rest = 1.0f - c;
    if (self->frame != 0) {
        s32 grey = 0xFF808080;
        f32 w = x * self->blend + y * (1.0f - self->blend) + self->w;
        f32 h = self->h;
        out.Pos(x * c + y * rest, self->y);
        out.Size(w, h);
        out.Color(grey);
        out.SetHorizontalAlign(0);
        out.SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(&out, 0);
        Font* o = self->frame->font;
        if (o != 0) {
            // the class's this-adjustment from its vtable, not a field
            o->vt->drawBox((Font*)((u8*)o + o->vt->adj9), self->frame, &out, &g_gsPacketWriter);
        }
    }
    // Each character slides in a step after the one before it
    FontCalls::Begin(self->font, 0, &g_gsPacketWriter);
    for (i = 0; i < n; i++) {
        s32 ch = self->text[i];
        f32 d;
        c = ClampFloatSelect::Of(self->blend / ((f32)(i + 1) / (f32)n), 0.0f, 1.0f);
        rest = 1.0f - c;
        FontCalls::Glyph(self->font, ch, self->color, &g_gsPacketWriter, c * x + rest * y, self->shownY);
        d = FontCalls::Advance(self->font, ch);
        x += d;
        y += d;
    }
    FontCalls::End(self->font, 0, &g_gsPacketWriter);
}
