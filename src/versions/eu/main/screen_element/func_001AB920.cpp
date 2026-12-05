// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the rate sits 784 (0x310) bytes further on than in US.
// Sets how fast the timer runs, in seconds per second (negative counts down).
void SetTimerRate(PalTimerElement* self, f32 rate)
{
    self->rate = rate;
}
