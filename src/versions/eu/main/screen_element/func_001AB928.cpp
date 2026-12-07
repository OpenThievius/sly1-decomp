// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: limit and onEnd sit 784 (0x310) bytes further on than in US.
// Sets the time at which the timer ends and the function to call then.
void SetTimerLimit(PalTimerElement* self, f32 limit, PalTimerElementFn onEnd)
{
    self->limit = limit;
    self->onEnd = onEnd;
}
