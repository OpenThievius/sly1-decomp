// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the fields from place on sit 0x310 bytes further on, and the screen's height and its
// scale are PAL's (468.6 for 492.8, 1.0926 and 0.9153 for 0.9091 and 1.1).

void PlaceAnchoredScreenElements(PalScreenElement* self);

void PlaceScreenElement(PalScreenElement* self) {
    ElementPlace* r = self->place;
    f32 x0 = 0.0f;
    f32 x1 = 640.0f;
    f32 y1 = 468.61016845703125f;
    f32 y0 = x0;

    if (r->anchor != -1) {
        PalScreenElement** objs = (PalScreenElement**)g_screenElements;
        ElementPlace* recs = (ElementPlace*)&g_elementPlaces;
        do {
            PalScreenElement* o = objs[r->anchor];
            if (o->vt->isOnScreenWith((ScreenElement*)o, (ScreenElement*)self)) {
                switch (r->relation) {
                case 0:
                    if (o->w != 0.0f) x0 = o->x + o->w;
                    break;
                case 1:
                    if (o->w != 0.0f) x1 = o->x;
                    break;
                case 2:
                    if (o->h != 0.0f) y0 = o->y + o->h;
                    break;
                case 3:
                    if (o->h != 0.0f) y1 = o->y;
                    break;
                }
                break;
            }
            r = &recs[r->anchor];
        } while (r->anchor != -1);
    }
    f32 a = self->place->dx;
    if (a == 0.0f) {
        self->shownX = (x1 - x0 - self->w) * 0.5f;
    } else if (0.0f < a) {
        self->shownX = x0 + a;
    } else {
        self->shownX = x1 + a - self->w;
    }
    f32 b = self->place->dy;
    if (b == 0.0f) {
        self->shownY = (y1 - y0 - self->h) * 0.5f;
    } else if (0.0f < b) {
        self->shownY = y0 + b;
    } else {
        self->shownY = y1 + b - self->h;
    }
    f32 t = TruncateFloat(self->shownY * 1.0925925970077515f) * 0.9152542352676392f;
    self->hiddenX = self->shownX;
    self->shownY = t;
    self->hiddenY = t;
    switch (self->place->from) {
    case 0: self->hiddenX = -self->w; break;
    case 1: self->hiddenX = 640.0f; break;
    case 2: self->hiddenY = -self->h; break;
    case 3: self->hiddenY = 468.61016845703125f; break;
    }
    s32 m = self->mode;
    if (m != 0) {
        if (m == 2) {
            self->x = self->shownX;
            self->y = self->shownY;
        }
    } else {
        self->x = self->hiddenX;
        self->y = self->hiddenY;
    }
    PlaceAnchoredScreenElements(self);
}
