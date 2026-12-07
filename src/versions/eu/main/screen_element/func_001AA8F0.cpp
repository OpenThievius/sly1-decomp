// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: mode, since and clock sit 784 (0x310) bytes further on than in US.
// Shows the element: a hidden or sliding-out element starts sliding in; a shown one
// restarts its hold time.
void ShowScreenElement(PalScreenElement* self)
{
    switch (self->mode) {
    case SCREEN_ELEMENT_MODE_HIDDEN:
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        self->vt->setMode((ScreenElement*)self, SCREEN_ELEMENT_MODE_SLIDING_IN);
        break;
    case SCREEN_ELEMENT_MODE_SHOWN:
        self->since = *self->clock;
        break;
    }
}
