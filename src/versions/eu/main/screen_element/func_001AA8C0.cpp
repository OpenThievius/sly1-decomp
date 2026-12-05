// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the field is at 0x558 (US 0x248).
// Sets the time the element takes to slide out.
void SetScreenElementSlideOutTime(PalScreenElement* self, f32 v)
{
    self->outTime = v;
}
