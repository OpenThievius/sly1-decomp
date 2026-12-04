// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the object is laid out 0x310 further on (PalPauseMenu).

void SetPauseMenuLayerPage(PalPauseMenu* self, s32 idx, s32 value)
{
    s32 s1;
    s32 s2;
    u32 i;
    s32* p;

    s2 = value;
    self->want[idx] = s2;
    p = self->want;
    for (i = 0; i < 3; i++) {
        if (*p != -1) {
            s2 = *p;
        }
        p++;
    }
    if (self->queued != 0) {
        s1 = self->queuedPage;
    } else {
        s1 = self->page;
    }
    ChangePauseMenuPage(self, s1, s2);
    if (s1 != s2) {
        if (self->mode == 0) {
            SetPauseMenuPage(self, s2);
        } else if (self->mode >= 0) {
          if (self->mode < 4) {
            if (s2 == -1) {
                self->queued = 0;
                self->queuedPage = s2;
            } else {
                self->queuedPage = s2;
                self->queued = 1;
                self->vt->setMode((ScreenElement*)self, 3);
            }
          }
        }
    }
    if (s2 == -1) {
        if (self->open != 0) {
            PopStackElement(&g_elementStack);
        }
    } else {
        if (self->open == 0) {
            PushStackElement(&g_elementStack, (ScreenElement*)self);
        }
    }
}
