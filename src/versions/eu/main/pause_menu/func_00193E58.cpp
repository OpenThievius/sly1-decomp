// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the whole object is laid out 0x310 further on (PalPauseMenu).

void InitPauseMenu(PalPauseMenu* self)
{
    SetupScreenElementText((ScreenElement*)self);
    if (IsFontLoaded(2)) {
        self->frame = (Font**)&g_pauseMenuBoxStyle;
        *self->frame = GetFontById(2);
    }
    self->page = -1;
    self->stage = -1;
    for (u32 i = 0; i < 3; i++) {
        self->want[i] = -1;
    }
    self->fade = 1.0f;
}
