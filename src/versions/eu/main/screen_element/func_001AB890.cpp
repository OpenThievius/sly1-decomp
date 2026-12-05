// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: every field from color on sits 784 (0x310) bytes further on than in US.
void SetTimerState(PalTimerElement* self, s32 state);
void StepTimer(PalTimerElement* self, f32 dt);

// Starts the timer at startTime with no limit, warning or callbacks, counting down one second per
// second, in gray, and shows it (not yet counting: StartTimerCounting).
void StartTimer(PalTimerElement* self, f32 startTime)
{
    self->onWarn = 0;
    self->warned = 0;
    self->limit = 0;
    self->onEnd = 0;
    self->hideWhenStopped = 0;
    self->color = TIMER_COLOR_GRAY;
    self->rate = -1.0f;
    self->lastSecond = -1;
    self->lastTenth = -1;
    self->warnAt = TIMER_NO_WARNING;
    self->time = startTime;
    SetTimerState(self, TIMER_STATE_SHOWN);
    StepTimer(self, 0.0f);
    self->vt->show((ScreenElement*)self);
}
