// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: hideWhenStopped sits 784 (0x310) bytes further on than in US.
void SetTimerState(PalTimerElement* self, s32 state);

// Stops the timer element (state 0) and sets its f290 flag.
void StopTimer(PalTimerElement* self)
{
    self->hideWhenStopped = 1;
    SetTimerState(self, 0);
}
