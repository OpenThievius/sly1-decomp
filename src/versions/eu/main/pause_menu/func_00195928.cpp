// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the page sits at 0x570 (not 0x260).

void SetPauseMenuPage(PalPauseMenu* self, s32 v)
{
    if (self->page != v) {
        self->page = v;
        if (v != -1) BuildPauseMenuPage(self);
    }
}
