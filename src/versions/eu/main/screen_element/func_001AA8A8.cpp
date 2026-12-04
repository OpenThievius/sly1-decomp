// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the field is at 0x558 (US 0x248).
f32 GetScreenElementSlideOutTime(PalScreenElement* self)
{
    return self->outTime;
}
