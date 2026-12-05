// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the mode sits at 0x560, the queued flag and page at 0x584 and 0x588 (not 0x250, 0x274 and 0x278).

// Slot 15 (hide): while a slide out waits to show a queued page, drops that page instead.
void HidePauseMenu(PalPauseMenu* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && self->queued != 0) {
        self->queued = 0;
        self->queuedPage = PAUSE_MENU_PAGE_NONE;
        return;
    }
    HideScreenElement((ScreenElement*)self);
}
