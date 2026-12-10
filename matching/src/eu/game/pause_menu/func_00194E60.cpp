// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the object is laid out 0x310 further on (PalPauseMenu).
void SetScreenElementMode(PalPauseMenu* self, s32 flag);

// Slot 16 (setMode): rebuilds the main page when the menu starts to show, and once the slide out
// finishes switches to the queued page and slides it back in.
void SetPauseMenuMode(PalPauseMenu* self, s32 mode)
{
    s32 nextMode = mode;

    if (self->mode == mode) return;
    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN && self->page == PAUSE_MENU_PAGE_PAUSED) {
        BuildPauseMenuPage(self);
    }
    if (mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        if (self->queued != 0) {
            SetPauseMenuPage(self, self->queuedPage);
            nextMode = SCREEN_ELEMENT_MODE_SLIDING_IN;
            self->queued = 0;
            self->queuedPage = PAUSE_MENU_PAGE_NONE;
        } else {
            if (self->page == PAUSE_MENU_PAGE_PAUSED) {
                BuildPauseMenuPage(self);
            }
        }
    }
    SetScreenElementMode(self, nextMode);
}
