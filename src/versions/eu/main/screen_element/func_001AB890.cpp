// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: every field from color on sits 784 (0x310) bytes further on than in US.
void SetTimerState(PalTimerElement* self, s32 state);
void StepTimer(PalTimerElement* self, f32 value);

// Starts the timer at x with no limit, warnings or callbacks, a falling rate of -1 per second
// and grey colour, and shows it.
void StartTimer(PalTimerElement* self, f32 x)
{
    self->onWarn = 0;
    self->warned = 0;
    self->limit = 0;
    self->onEnd = 0;
    self->hideWhenStopped = 0;
    self->color = 0xFF808080;
    self->rate = -1.0f;
    self->lastSecond = -1;
    self->lastTenth = -1;
    self->warnAt = 3.4028235e+38f;
    self->time = x;
    SetTimerState(self, 1);
    StepTimer(self, 0.0f);
    self->vt->show((ScreenElement*)self);
}
