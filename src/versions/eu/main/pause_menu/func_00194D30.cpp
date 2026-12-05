// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the object is laid out 0x310 further on (PalPauseMenu).

void SetPauseMenuLayerPage(PalPauseMenu* self, s32 idx, s32 value)
{
    s32 oldPage;
    s32 newPage;
    u32 i;
    s32* p;

    newPage = value;
    self->want[idx] = newPage;
    p = self->want;
    for (i = 0; i < 3; i++) {
        if (*p != -1) {
            newPage = *p;
        }
        p++;
    }
    if (self->queued != 0) {
        oldPage = self->queuedPage;
    } else {
        oldPage = self->page;
    }
    ChangePauseMenuPage(self, oldPage, newPage);
    if (oldPage != newPage) {
        if (self->mode == 0) {
            SetPauseMenuPage(self, newPage);
        } else if (self->mode >= 0) {
          if (self->mode < 4) {
            if (newPage == -1) {
                self->queued = 0;
                self->queuedPage = newPage;
            } else {
                self->queuedPage = newPage;
                self->queued = 1;
                self->vt->setMode((ScreenElement*)self, 3);
            }
          }
        }
    }
    if (newPage == -1) {
        if (self->open != 0) {
            PopStackElement(&g_elementStack);
        }
    } else {
        if (self->open == 0) {
            PushStackElement(&g_elementStack, (ScreenElement*)self);
        }
    }
}
