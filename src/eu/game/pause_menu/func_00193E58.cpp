// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the whole object is laid out 0x310 further on (PalPauseMenu).
// Slot 1: installs the menu's box style when its font is loaded and starts with no page and no
// layer asking for one.
void InitPauseMenu(PalPauseMenu* self)
{
    SetupScreenElementText((ScreenElement*)self);
    if (IsFontLoaded(PAUSE_MENU_FONT_ID)) {
        self->frame = &g_pauseMenuBoxStyle;
        self->frame->font = GetFontById(PAUSE_MENU_FONT_ID);
    }
    self->page = PAUSE_MENU_PAGE_NONE;
    self->stage = PAUSE_MENU_PAGE_NONE;
    for (u32 layer = 0; layer < PAUSE_MENU_LAYER_COUNT; layer++) {
        self->want[layer] = PAUSE_MENU_PAGE_NONE;
    }
    self->fade = 1.0f;
}
