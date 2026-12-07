// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: state and stateSince sit 784 (0x310) bytes further on than in US.
// Changes the timer's state (a TimerState) and stamps the time of the change.
void SetTimerState(PalTimerElement* self, s32 state)
{
    if (self->state != state) {
        self->state = state;
        self->stateSince = g_gameTime;
    }
}
