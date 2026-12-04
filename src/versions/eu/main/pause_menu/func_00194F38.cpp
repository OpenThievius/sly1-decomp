// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the mode sits at 0x560, the queued flag and page at 0x584 and 0x588 (not 0x250, 0x274 and 0x278).

void HidePauseMenu(PalPauseMenu* self)
{
    if (self->mode == 3 && self->queued != 0) {
        self->queued = 0;
        self->queuedPage = -1;
        return;
    }
    HideScreenElement((ScreenElement*)self);
}
