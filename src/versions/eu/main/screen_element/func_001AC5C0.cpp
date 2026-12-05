// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Sets up a framed element with a 1.25 scaled copy of its font and the frame font
// (D_eu_0027DB20, PAL's g_framedElementStyle); the frame cell sits at 0x520 (US 0x210).
extern FrameStyle D_eu_0027DB20;

void SetupScreenElementText(PalScreenElement* self);
s32 IsFontLoaded(s32 a);

// Sets up a framed element (its init slot) with a 1.25 scaled copy of its font and, once the
// frame font is loaded, the shared frame style.
void InitFramedElement(PalScreenElement* self)
{
    SetupScreenElementText(self);
    Font* font = self->font;
    self->font = font->Clone(1.25f, 1.25f);
    if (IsFontLoaded(SCREEN_ELEMENT_FRAME_FONT) != 0) {
        self->frame = &D_eu_0027DB20;
        self->frame->font = GetFontById(SCREEN_ELEMENT_FRAME_FONT);
    }
}
