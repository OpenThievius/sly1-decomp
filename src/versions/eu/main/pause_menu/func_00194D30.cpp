// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the object is laid out 0x310 further on (PalPauseMenu).

// Sets the page `layer` asks for and shows the highest layer's page, as US's.
void SetPauseMenuLayerPage(PalPauseMenu* self, s32 layer, s32 page)
{
    s32 oldPage;
    s32 newPage;
    u32 i;

    newPage = page;
    self->want[layer] = newPage;
    for (i = 0; i < PAUSE_MENU_LAYER_COUNT; i++) {
        if (self->want[i] != PAUSE_MENU_PAGE_NONE) {
            newPage = self->want[i];
        }
    }
    // The page on view, or the one already waiting for the slide out.
    if (self->queued != 0) {
        oldPage = self->queuedPage;
    } else {
        oldPage = self->page;
    }
    ChangePauseMenuPage(self, oldPage, newPage);
    if (oldPage != newPage) {
        switch (self->mode) {
        case SCREEN_ELEMENT_MODE_HIDDEN:
            SetPauseMenuPage(self, newPage);
            break;
        case SCREEN_ELEMENT_MODE_SLIDING_IN:
        case SCREEN_ELEMENT_MODE_SHOWN:
        case SCREEN_ELEMENT_MODE_SLIDING_OUT:
            // Shown: slide out first; SetPauseMenuMode switches to the queued page once hidden.
            if (newPage == PAUSE_MENU_PAGE_NONE) {
                self->queued = 0;
                self->queuedPage = newPage;
            } else {
                self->queuedPage = newPage;
                self->queued = 1;
                self->vt->setMode((ScreenElement*)self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
            }
            break;
        }
    }
    if (newPage == PAUSE_MENU_PAGE_NONE) {
        if (self->open != 0) {
            PopStackElement(&g_elementStack);
        }
    } else {
        if (self->open == 0) {
            PushStackElement(&g_elementStack, (ScreenElement*)self);
        }
    }
}
