// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's state change of a sliding UI object (the fields 0x310 later): picks the new position and
// speed for the mode and notifies.
void PlaceScreenElement(PalScreenElement* self);

void SetScreenElementMode(PalScreenElement* self, s32 mode)
{
    if (self->mode == mode) {
        return;
    }
    s32 notify = 0;
    switch (mode) {
    case 1:
    case 3:
        if (mode == 1) {
            self->offset = self->blend * self->vt->slideInTime((ScreenElement*)self);
        } else {
            self->offset = (1.0f - self->blend) * self->vt->slideOutTime((ScreenElement*)self);
        }
        if (self->mode == 0 || self->mode == 2) {
            notify = 1;
        }
        break;
    case 2:
        notify = 1;
        self->x = self->shownX;
        self->y = self->shownY;
        self->blend = 1.0f;
        self->offset = 0.0f;
        break;
    case 0:
        notify = 1;
        self->x = self->hiddenX;
        self->y = self->hiddenY;
        self->blend = 0.0f;
        self->offset = 0.0f;
        break;
    }
    self->mode = mode;
    self->since = *self->clock;
    if (notify) {
        PlaceScreenElement(self);
    }
}
