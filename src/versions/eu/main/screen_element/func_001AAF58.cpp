// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: since and clock sit 784 (0x310) bytes further on than in US.
// Chooses the clock the element reads its times from (the elapsed-time clock for 0), restarting
// its timer when it changes.
void SetScreenElementClock(PalScreenElement* self, f32* clock)
{
    if (self->clock != clock) {
        if (clock == 0) {
            clock = &g_elapsedTime;
        }
        self->since = *clock;
    }
    self->clock = clock;
}
