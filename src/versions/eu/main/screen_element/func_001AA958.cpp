// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: mode sits 784 (0x310) bytes further on than in US.
// Hides the element: one sliding in or shown starts sliding out.
void HideScreenElement(PalScreenElement* self)
{
    s32 mode = self->mode;
    // Two nested tests: one test of the range (|| or &&) folds into a subtract-and-compare
    if (mode < SCREEN_ELEMENT_MODE_SLIDING_OUT) {
        if (mode > SCREEN_ELEMENT_MODE_HIDDEN) {
            self->vt->setMode((ScreenElement*)self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
        }
    }
}
