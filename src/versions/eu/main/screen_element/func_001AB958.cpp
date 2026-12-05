// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: hideWhenStopped sits 784 (0x310) bytes further on than in US.
void SetTimerState(PalTimerElement* self, s32 state);

// Stops the timer and has its element hide at once.
void StopTimer(PalTimerElement* self)
{
    self->hideWhenStopped = 1;
    SetTimerState(self, TIMER_STATE_STOPPED);
}
