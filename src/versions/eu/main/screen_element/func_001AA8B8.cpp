// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the field is at 0x554 (US 0x244).
void SetScreenElementHoldTime(PalScreenElement* self, f32 v)
{
    self->holdTime = v;
}
