// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's state change of a sliding UI object (the fields 0x310 later): a slide that starts part way keeps how
// far it had come, as time already gone; hidden and shown snap the element to their place. Places
// the element again when it leaves or reaches a resting mode.
void PlaceScreenElement(PalScreenElement* self);

void SetScreenElementMode(PalScreenElement* self, s32 mode)
{
    if (self->mode == mode) {
        return;
    }
    s32 placeAgain = 0;
    switch (mode) {
    case SCREEN_ELEMENT_MODE_SLIDING_IN:
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        if (mode == SCREEN_ELEMENT_MODE_SLIDING_IN) {
            self->offset = self->blend * self->vt->slideInTime((ScreenElement*)self);
        } else {
            self->offset = (1.0f - self->blend) * self->vt->slideOutTime((ScreenElement*)self);
        }
        if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN || self->mode == SCREEN_ELEMENT_MODE_SHOWN) {
            placeAgain = 1;
        }
        break;
    case SCREEN_ELEMENT_MODE_SHOWN:
        placeAgain = 1;
        self->x = self->shownX;
        self->y = self->shownY;
        self->blend = 1.0f;
        self->offset = 0.0f;
        break;
    case SCREEN_ELEMENT_MODE_HIDDEN:
        placeAgain = 1;
        self->x = self->hiddenX;
        self->y = self->hiddenY;
        self->blend = 0.0f;
        self->offset = 0.0f;
        break;
    }
    self->mode = mode;
    self->since = *self->clock;
    if (placeAgain) {
        PlaceScreenElement(self);
    }
}
