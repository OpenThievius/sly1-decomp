// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the object is laid out 0x310 further on (PalPauseMenu).
void SetScreenElementMode(PalPauseMenu* self, s32 flag);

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
