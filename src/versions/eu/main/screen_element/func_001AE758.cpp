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
    f32 slideTime = 0.25f;
    u16 glyphText[2];
    s32 glyph;

    SetupScreenElementText(self);
    SetScreenElementSlideInTime(self, slideTime);
    SetScreenElementSlideOutTime(self, slideTime);
    SetScreenElementHoldTime(self, 0.0f);
    Font* font = GetFontById(FONT_ID_ICONS);
    f32 scale = *(f32*)&g_cyclingGlyphElementScale;
    self->font = font;
    SetScreenElementScale(self, scale);
    glyph = GetCyclingGlyph();
    glyphText[1] = 0;
    glyphText[0] = glyph;
    self->vt->setText((ScreenElement*)self, (const char*)glyphText);
    self->text[0] = 0;
}
