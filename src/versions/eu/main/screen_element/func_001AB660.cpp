// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: mode, state, stateSince and hideWhenStopped sit 784 (0x310) bytes further on than in US.
void UpdateScreenElementSlide(PalScreenElement* self);
void StepTimer(PalTimerElement* self, f32 value);

// Per-frame update of a timer element: updates the slide; while the timer is stopped (state 0)
// in mode 1 or 2 it hides itself after a second or when f290 is set, otherwise it steps the
// timer by the frame time.
void UpdateTimerElement(PalTimerElement* self)
{
    UpdateScreenElementSlide(self);
    if (self->mode == 0) {
        return;
    }
    if (self->state == 0) {
        s32 close = (1.0f <= g_gameTime - self->stateSince);
        if ((u32)(self->mode - 1) < 2) {
            if (self->hideWhenStopped != 0 || close) {
                self->vt->hide((ScreenElement*)self);
            }
        }
    } else {
        StepTimer(self, g_frameDt);
    }
}
