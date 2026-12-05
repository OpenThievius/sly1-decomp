// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: mode sits 784 (0x310) bytes further on than in US.
// Whether two elements are on the screen together, for placing one against the other: both
// sliding in or shown, both sliding out, or the other sliding out while this one is shown.
s32 AreScreenElementsTogether(PalScreenElement* self, PalScreenElement* other)
{
    s32 together = 0;
    s32 mode = self->mode;
    if ((IsArrivingOrShown(mode) && IsArrivingOrShown(other->mode))
        || (mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && other->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT)
        || (other->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && mode == SCREEN_ELEMENT_MODE_SHOWN)) {
        together = 1;
    }
    return together;
}
