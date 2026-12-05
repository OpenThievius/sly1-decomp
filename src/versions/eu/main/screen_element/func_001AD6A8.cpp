// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitHintGlyphElement: a copy of font 2 at scale 1.0, the text "B" (D_eu_0024E348, set
// through func_eu_001AB238) and the flag at 0x570 cleared.
extern char D_eu_0024E348[];

void SetupScreenElementText(PalScreenElement* self);
void SetScreenElementByteText(PalScreenElement* self, const char* s);

void InitHintGlyphElement(PalHintGlyphElement* self)
{
    SetupScreenElementText(self);
    Font* font = GetFontById(FONT_ID_COUNTER);
    const FontVt* vt = font->vt;
    // the class's this-adjustment from its vtable, not a field
    self->font = vt->clone((Font*)((u8*)font + vt->adj1), 1.0f, 1.0f);
    SetScreenElementByteText(self, D_eu_0024E348);
    self->flag = 0;
}
