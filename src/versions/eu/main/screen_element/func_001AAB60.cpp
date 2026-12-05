// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the fields from place on sit 0x310 bytes further on, and the screen's height and its
// scale are PAL's (468.6 for 492.8, 1.0926 and 0.9153 for 0.9091 and 1.1).
// PAL's screen lines are 0.9153 layout units high.
#define PAL_SCREEN_LINE_HEIGHT 0.9152542352676392f
#define PAL_SCREEN_LINES_PER_UNIT 1.0925925970077515f    // 1 / PAL_SCREEN_LINE_HEIGHT

void PlaceAnchoredScreenElements(PalScreenElement* self);

// Works out where a screen element shows and hides: it is placed inside the 640 x 468.6 screen,
// after the other elements it is anchored to (relation 0 to 3 is right, left, below, above them),
// with dx and dy as margins (0 centers; negative counts from the far edge). Then sets the hidden
// position from the side it slides in from and moves the element to match its mode.
void PlaceScreenElement(PalScreenElement* self)
{
    ElementPlace* place = self->place;
    f32 left = 0.0f;
    f32 right = SCREEN_WIDTH;
    f32 bottom = PAL_SCREEN_HEIGHT;
    f32 top = 0.0f;

    // The free area: the screen, less the first element along the anchor chain that is on screen
    // with this one
    if (place->anchor != SCREEN_ELEMENT_NONE) {
        PalScreenElement* const* elements = (PalScreenElement* const*)g_screenElements;
        ElementPlace* places = g_elementPlaces.e;
        do {
            PalScreenElement* anchor = elements[place->anchor];
            if (anchor->vt->isOnScreenWith((ScreenElement*)anchor, (ScreenElement*)self)) {
                switch (place->relation) {
                case ELEMENT_RELATION_RIGHT_OF:
                    if (anchor->w != 0.0f) left = anchor->x + anchor->w;
                    break;
                case ELEMENT_RELATION_LEFT_OF:
                    if (anchor->w != 0.0f) right = anchor->x;
                    break;
                case ELEMENT_RELATION_BELOW:
                    if (anchor->h != 0.0f) top = anchor->y + anchor->h;
                    break;
                case ELEMENT_RELATION_ABOVE:
                    if (anchor->h != 0.0f) bottom = anchor->y;
                    break;
                }
                break;
            }
            place = &places[place->anchor];
        } while (place->anchor != SCREEN_ELEMENT_NONE);
    }
    // The shown place within it, snapped to whole screen lines (0.915 units each)
    f32 dx = self->place->dx;
    if (dx == 0.0f) {
        self->shownX = (right - left - self->w) * 0.5f;
    } else if (0.0f < dx) {
        self->shownX = left + dx;
    } else {
        self->shownX = right + dx - self->w;
    }
    f32 dy = self->place->dy;
    if (dy == 0.0f) {
        self->shownY = (bottom - top - self->h) * 0.5f;
    } else if (0.0f < dy) {
        self->shownY = top + dy;
    } else {
        self->shownY = bottom + dy - self->h;
    }
    f32 lineY = TruncateFloat(self->shownY * PAL_SCREEN_LINES_PER_UNIT) * PAL_SCREEN_LINE_HEIGHT;
    self->hiddenX = self->shownX;
    self->shownY = lineY;
    self->hiddenY = lineY;
    // The hidden place, past the edge it slides in from
    switch (self->place->from) {
    case SCREEN_EDGE_LEFT: self->hiddenX = -self->w; break;
    case SCREEN_EDGE_RIGHT: self->hiddenX = SCREEN_WIDTH; break;
    case SCREEN_EDGE_TOP: self->hiddenY = -self->h; break;
    case SCREEN_EDGE_BOTTOM: self->hiddenY = PAL_SCREEN_HEIGHT; break;
    }
    s32 mode = self->mode;
    if (mode != SCREEN_ELEMENT_MODE_HIDDEN) {
        if (mode == SCREEN_ELEMENT_MODE_SHOWN) {
            self->x = self->shownX;
            self->y = self->shownY;
        }
    } else {
        self->x = self->hiddenX;
        self->y = self->hiddenY;
    }
    PlaceAnchoredScreenElements(self);
}
