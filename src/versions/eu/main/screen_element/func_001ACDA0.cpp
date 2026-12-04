// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitCopiedTextCaption: a copy of font 0 at scale 1.0, text scale 0.8, a slide-out of half
// a second and the frame font (D_eu_0027DB60, PAL's g_copiedCaptionStyle); the fields sit 0x310
// later than in US.
extern FrameStyle D_eu_0027DB60;
void SetupScreenElementText(PalScreenElement* self);
s32 IsFontLoaded(s32 i);

void InitCopiedTextCaption(PalCopiedTextCaption* self)
{
    SetupScreenElementText(self);
    Font* o = GetFontById(0);
    const FontVt* vt = o->vt;
    // the class's this-adjustment from its vtable, not a field
    self->font = vt->clone((Font*)((u8*)o + vt->adj1), 1.0f, 1.0f);
    self->scale = 0.8f;
    self->outTime = 0.5f;
    if (IsFontLoaded(2) != 0) {
        self->frame = &D_eu_0027DB60;
        Font* r = GetFontById(2);
        self->frame->font = r;
    }
}
