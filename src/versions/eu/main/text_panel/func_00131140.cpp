// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the object's fields are 0x28C later (value .. tickScroll at 0x58C .. 0x5A0).
void SetTextPanelSubject(PalCaptionBox* self, BaseObject* value);

void ClearTextPanel(PalCaptionBox* self)
{
    self->vt->setText((ScreenElement*)self, 0);
    SetTextPanelSubject(self, 0);
    self->value = 0;
    self->stickX = 0;
    self->stickY = 0;
    self->tickScroll = 0.4f;
}
