// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the object is laid out 0x310 further on (PalPauseMenu).
void SetScreenElementMode(PalPauseMenu* self, s32 flag);

// Slot 16 (setMode): rebuilds the main page as the menu shows, and switches to the queued page
// once the slide out finishes.
void SetPauseMenuMode(PalPauseMenu* self, s32 v)
{
    s32 flag = v;

    if (self->mode == v) return;
    if (self->mode == 0 && self->page == 0) {
        BuildPauseMenuPage(self);
    }
    if (v == 0) {
        if (self->queued != 0) {
            SetPauseMenuPage(self, self->queuedPage);
            flag = 1;
            self->queued = 0;
            self->queuedPage = -1;
        } else {
            if (self->page == 0) {
                BuildPauseMenuPage(self);
            }
        }
    }
    SetScreenElementMode(self, flag);
}
