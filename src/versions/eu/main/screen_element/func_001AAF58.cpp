// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: since and clock sit 784 (0x310) bytes further on than in US.
void SetScreenElementClock(PalScreenElement* self, f32* p)
{
    if (self->clock != p) {
        if (p == 0) {
            p = &g_elapsedTime;
        }
        self->since = *p;
    }
    self->clock = p;
}
