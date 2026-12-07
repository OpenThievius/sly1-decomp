// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the field is at 0x554 (US 0x244).
// The time the element stays shown before it slides out (0 for ever).
f32 GetScreenElementHoldTime(PalScreenElement* self)
{
    return self->holdTime;
}
