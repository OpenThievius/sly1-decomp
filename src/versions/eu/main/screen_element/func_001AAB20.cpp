// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: w and h sit 784 (0x310) bytes further on than in US.
void PlaceScreenElement(PalScreenElement* self);

// Sets the element's width and height (a negative value leaves that one as it is) and places it
// again.
void SetScreenElementSize(PalScreenElement* self, f32 x, f32 y)
{
    if (0.0f <= x) {
        self->w = x;
    }
    if (0.0f <= y) {
        self->h = y;
    }
    PlaceScreenElement(self);
}
