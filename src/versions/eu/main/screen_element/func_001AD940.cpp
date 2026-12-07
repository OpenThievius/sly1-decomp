// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitLetterboxElement: the defaults, and a slide-out of half a second (0x558, US 0x248).
void SetupScreenElementText(PalScreenElement* self);

void InitLetterboxElement(PalScreenElement* self)
{
    SetupScreenElementText(self);
    self->outTime = 0.5f;
}
