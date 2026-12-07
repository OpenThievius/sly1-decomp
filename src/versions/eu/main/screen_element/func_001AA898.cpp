// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the field is at 0x550 (US 0x240).
// The time the element takes to slide in.
f32 GetScreenElementSlideInTime(PalScreenElement* self)
{
    return self->inTime;
}
