// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the caption's colour, frame, object, sound and time sit 0x310 later than US's
// (PalObjectScreenCaption); the code is US's.

void InitSelectionCaption(PalObjectScreenCaption* self)
{
    SetupScreenElementText((ScreenElement*)self);
    if (IsFontLoaded(2)) {
        self->frame = (Font**)&g_selectionCaptionFrame;
        *self->frame = GetFontById(2);
    }
    SetScreenElementHoldTime((ScreenElement*)self, 0.0f);
    self->node = 0;
    *(u32*)self->rgba.c = 0xDF7F7F7F;
    self->sound = 0;
    self->lastAt = -g_choiceSoundGap;
}
