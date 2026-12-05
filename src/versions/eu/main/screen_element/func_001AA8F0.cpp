// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: mode, since and clock sit 784 (0x310) bytes further on than in US.
// Shows the element: in mode 0 or 3 it starts the slide-in (m16, 1), in mode 2 it only restarts
// its hold timer.
void ShowScreenElement(PalScreenElement* self)
{
    s32 s = self->mode;
    if (s == 2) {
        goto store;
    }
    if (s < 3) {
        if (s == 0) {
            goto call;
        }
        return;
    }
    if (s != 3) {
        return;
    }
call:
    self->vt->setMode((ScreenElement*)self, 1);
    return;
store:
    self->since = *self->clock;
}
