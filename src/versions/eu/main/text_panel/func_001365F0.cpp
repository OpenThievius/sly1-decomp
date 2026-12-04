// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the state is at 0x570 (US 0x260).
f32 GetScreenElementSlideInTime(PalScreenElement* self);

f32 GetTextPanelSlideInTime(PalCaptionBox* self)
{
    switch (self->state) {
    case 1:
    case 2:
    case 5:
        return 0.0f;
    case 3:
    case 4:
    default:
        return GetScreenElementSlideInTime(self);
    }
}
