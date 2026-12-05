// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitCopiedTextCaption: a copy of font 0 at scale 1.0, text scale 0.8, a slide-out of half
// a second and the frame font (D_eu_0027DB60, PAL's g_copiedCaptionStyle); the fields sit 0x310
// later than in US.
extern FrameStyle D_eu_0027DB60;
void SetupScreenElementText(PalScreenElement* self);
s32 IsFontLoaded(s32 i);

// Sets up a caption (its init slot) with an unscaled copy of font 0 drawn at scale 0.8, a
// half-second slide-out and, once the frame font is loaded, its frame style.
void InitCopiedTextCaption(PalCopiedTextCaption* self)
{
    SetupScreenElementText(self);
    Font* baseFont = GetFontById(0);
    const FontVt* vt = baseFont->vt;
    // the class's this-adjustment from its vtable, not a field
    self->font = vt->clone((Font*)((u8*)baseFont + vt->adj1), 1.0f, 1.0f);
    self->scale = 0.8f;
    self->outTime = 0.5f;
    if (IsFontLoaded(SCREEN_ELEMENT_FRAME_FONT) != 0) {
        self->frame = &D_eu_0027DB60;
        Font* frameFont = GetFontById(SCREEN_ELEMENT_FRAME_FONT);
        self->frame->font = frameFont;
    }
}
