// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the mode sits at 0x560 and the queued flag at 0x584 (not 0x250 and 0x274).

// Slot 14 (show): ignored while a queued page waits for the slide out.
void ShowPauseMenu(PalPauseMenu* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && self->queued != 0) return;
    ShowScreenElement((ScreenElement*)self);
}
