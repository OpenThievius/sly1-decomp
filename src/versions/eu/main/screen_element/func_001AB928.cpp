// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: limit and onEnd sit 784 (0x310) bytes further on than in US.
void SetTimerLimit(PalTimerElement* self, f32 limit, PalTimerElementFn onEnd)
{
    self->limit = limit;
    self->onEnd = onEnd;
}
