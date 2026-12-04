// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitLetterGlyphElement: font 2, and the 16-bit glyph of the two Mz. Ruby elements (text ids
// 0x4C and 0x4B) set through the element's own setText.
void SetupScreenElementText(PalScreenElement* self);

void InitLetterGlyphElement(PalScreenElement* self)
{
    u16 glyph[2];
    SetupScreenElementText(self);
    self->font = GetFontById(2);
    if ((u8*)self == (u8*)&g_mzRubyResponseGlyphElement) {
        glyph[1] = 0;
        glyph[0] = 0x4C;
    } else if ((u8*)self == (u8*)&g_mzRubyCallGlyphElement) {
        glyph[1] = 0;
        glyph[0] = 0x4B;
    }
    self->vt->setText((ScreenElement*)self, (const char*)glyph);
}
