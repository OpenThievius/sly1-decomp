// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: mode, state, stateSince and hideWhenStopped sit 784 (0x310) bytes further on than in US.
void UpdateScreenElementSlide(PalScreenElement* self);
void StepTimer(PalTimerElement* self, f32 dt);

// Per-frame update of a timer element: updates the slide; once the timer has stopped, an element
// sliding in or shown hides itself (at once when hideWhenStopped is set, otherwise a second after
// stopping); a running timer steps by the frame time.
void UpdateTimerElement(PalTimerElement* self)
{
    UpdateScreenElementSlide(self);
    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        return;
    }
    if (self->state == TIMER_STATE_STOPPED) {
        s32 stoppedASecondAgo = (1.0f <= g_gameTime - self->stateSince);
        // mode 1 or 2: sliding in or shown
        if ((u32)(self->mode - SCREEN_ELEMENT_MODE_SLIDING_IN) < 2) {
            if (self->hideWhenStopped != 0 || stoppedASecondAgo) {
                self->vt->hide((ScreenElement*)self);
            }
        }
    } else {
        StepTimer(self, g_frameDt);
    }
}
