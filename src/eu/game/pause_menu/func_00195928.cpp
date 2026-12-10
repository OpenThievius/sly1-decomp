// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the page sits at 0x570 (not 0x260).

// Shows `page` and builds it (PAUSE_MENU_PAGE_NONE shows none).
void SetPauseMenuPage(PalPauseMenu* self, s32 page)
{
    if (self->page != page) {
        self->page = page;
        if (page != PAUSE_MENU_PAGE_NONE) BuildPauseMenuPage(self);
    }
}
