// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the scale is at 0x51C (US 0x20C).
void SetScreenElementScale(PalScreenElement* self, f32 v)
{
    self->scale = v;
}
