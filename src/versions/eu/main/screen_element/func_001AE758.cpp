// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitCyclingGlyphElement: its glyph is a 16-bit text of one character, and the text's
// first character at 8 is 16-bit too.
void SetupScreenElementText(PalScreenElement* self);
void SetScreenElementSlideInTime(PalScreenElement* self, f32 v);
void SetScreenElementSlideOutTime(PalScreenElement* self, f32 v);
void SetScreenElementHoldTime(PalScreenElement* self, f32 v);
void SetScreenElementScale(PalScreenElement* self, f32 v);

void InitCyclingGlyphElement(PalScreenElement* self)
{
    f32 k = 0.25f;
    u16 glyph[2];
    s32 v;

    SetupScreenElementText(self);
    SetScreenElementSlideInTime(self, k);
    SetScreenElementSlideOutTime(self, k);
    SetScreenElementHoldTime(self, 0.0f);
    Font* r = GetFontById(1);
    f32 g = *(f32*)&g_cyclingGlyphElementScale;
    self->font = r;
    SetScreenElementScale(self, g);
    v = GetCyclingGlyph();
    glyph[1] = 0;
    glyph[0] = v;
    self->vt->setText((ScreenElement*)self, (const char*)glyph);
    self->text[0] = 0;
}
