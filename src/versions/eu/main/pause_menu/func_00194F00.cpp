// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the mode sits at 0x560 and the queued flag at 0x584 (not 0x250 and 0x274).

void ShowPauseMenu(PalPauseMenu* self)
{
    if (self->mode == 3 && self->queued != 0) return;
    ShowScreenElement((ScreenElement*)self);
}
