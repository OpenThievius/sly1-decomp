// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitPointerTextCaption: a 0.9 scaled copy of its font, a grey colour and the frame font;
// the colour and frame sit at 0x518 and 0x520 (US 0x208 and 0x210).
void SetupScreenElementText(PalScreenElement* self);
s32 IsFontLoaded(s32 k);

void InitPointerTextCaption(PalPointerTextCaption* self)
{
    SetupScreenElementText(self);
    Font* font = self->font;
    const FontVt* vt = font->vt;
    // the class's this-adjustment from its vtable, not a field
    self->font = vt->clone((Font*)((u8*)font + vt->adj1), 0.9f, 0.9f);
    self->color = 0xDF7F7F7F;
    if (IsFontLoaded(2) != 0) {
        self->frame = (Font**)&g_pointerCaptionStyle;
        *self->frame = GetFontById(2);
    }
}
