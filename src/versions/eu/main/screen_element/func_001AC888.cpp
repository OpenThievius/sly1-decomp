// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitPointerTextCaption: a 0.9 scaled copy of its font, a grey colour and the frame font;
// the colour and frame sit at 0x518 and 0x520 (US 0x208 and 0x210).
void SetupScreenElementText(PalScreenElement* self);
s32 IsFontLoaded(s32 k);

// Sets up a caption (its init slot) with a 0.9 scaled copy of its font, a translucent grey colour
// and, once the frame font is loaded, its frame style.
void InitPointerTextCaption(PalPointerTextCaption* self)
{
    SetupScreenElementText(self);
    Font* font = self->font;
    const FontVt* vt = font->vt;
    // the class's this-adjustment from its vtable, not a field
    self->font = vt->clone((Font*)((u8*)font + vt->adj1), 0.9f, 0.9f);
    self->color = 0xDF7F7F7F;
    if (IsFontLoaded(SCREEN_ELEMENT_FRAME_FONT) != 0) {
        self->frame = &g_pointerCaptionStyle;
        self->frame->font = GetFontById(SCREEN_ELEMENT_FRAME_FONT);
    }
}
