// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitLetterGlyphElement: the counters' font, and the 16-bit glyph of the two Mz. Ruby
// elements ('L' and 'K') set through the element's own setText.
void SetupScreenElementText(PalScreenElement* self);

void InitLetterGlyphElement(PalScreenElement* self)
{
    u16 glyph[2];
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_COUNTER);
    if ((u8*)self == (u8*)&g_mzRubyResponseGlyphElement) {
        glyph[1] = 0;
        glyph[0] = MZ_RUBY_RESPONSE_GLYPH;
    } else if ((u8*)self == (u8*)&g_mzRubyCallGlyphElement) {
        glyph[1] = 0;
        glyph[0] = MZ_RUBY_CALL_GLYPH;
    }
    self->vt->setText((ScreenElement*)self, (const char*)glyph);
}
