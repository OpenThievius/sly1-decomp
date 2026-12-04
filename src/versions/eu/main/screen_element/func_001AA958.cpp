// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: mode sits 784 (0x310) bytes further on than in US.
void HideScreenElement(PalScreenElement* self)
{
    s32 m = self->mode;
    if (m < 3) {
        if (m > 0) {
            self->vt->setMode((ScreenElement*)self, 3);
        }
    }
}
