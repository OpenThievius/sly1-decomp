// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: lastSecond, lastTenth, warnAt and hideWhenStopped sit 784 (0x310) bytes further on than in US.
void SetupScreenElementText(PalScreenElement* self);
void SetTimerState(PalTimerElement* self, s32 state);

// Sets up a timer element in font 2 with no seconds or tenths shown yet, no warning time and
// the stopped state.
void InitTimerElement(PalTimerElement* self)
{
    SetupScreenElementText(self);
    self->font = GetFontById(2);
    self->lastTenth = self->lastSecond = -1;
    self->warnAt = 3.4028235e+38f;
    self->hideWhenStopped = 1;
    SetTimerState(self, 0);
}
