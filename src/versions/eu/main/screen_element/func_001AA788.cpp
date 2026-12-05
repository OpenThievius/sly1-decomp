// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the scale is at 0x51C (US 0x20C).
// Sets the scale the element's text is measured and drawn at.
void SetScreenElementScale(PalScreenElement* self, f32 scale)
{
    self->scale = scale;
}
