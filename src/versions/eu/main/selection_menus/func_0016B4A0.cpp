// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Sets up the selection caption's text, frame, colour and sound timer (InitSelectionCaption in
// selection_menus.cpp). PAL: the caption's colour, frame, object, sound and time sit 0x310 later
// than US's (PalObjectScreenCaption); the code is US's.

void InitSelectionCaption(PalObjectScreenCaption* self)
{
    SetupScreenElementText((ScreenElement*)self);
    if (IsFontLoaded(2)) {
        self->frame = &g_selectionCaptionFrame;
        self->frame->font = GetFontById(2);
    }
    SetScreenElementHoldTime((ScreenElement*)self, 0.0f);
    self->node = 0;
    *(u32*)self->rgba.c = SELECTION_TEXT_COLOR;
    self->sound = 0;
    self->lastAt = -g_choiceSoundGap;
}
