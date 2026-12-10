// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Sets up the hideout caption's text, frame, color and sound timer (InitHideoutCaption in
// selection_menus.cpp). PAL: the caption's color, frame, object, sound and time sit 0x310 later
// than US's (PalObjectScreenCaption); the code is US's.

void InitHideoutCaption(PalObjectScreenCaption* self)
{
    SetupScreenElementText((ScreenElement*)self);
    if (IsFontLoaded(2)) {
        self->frame = &g_hideoutCaptionFrame;
        self->frame->font = GetFontById(2);
    }
    SetScreenElementHoldTime((ScreenElement*)self, 0.0f);
    self->node = 0;
    *(u32*)self->rgba.c = HIDEOUT_TEXT_COLOR;
    self->sound = 0;
    self->lastAt = -g_hideoutChoiceSoundGap;
}
