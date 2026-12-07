// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the field is at 0x554 (US 0x244).
// Sets the time the element stays shown (0 for ever).
void SetScreenElementHoldTime(PalScreenElement* self, f32 v)
{
    self->holdTime = v;
}
