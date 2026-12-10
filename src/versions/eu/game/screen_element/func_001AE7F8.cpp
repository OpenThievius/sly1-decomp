// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the flag is at 0x570 (US 0x260).
void SetScreenElementMode(PalScreenElement* self, s32 mode);

// Sets the element's mode; hiding it also clears its flag (shown with the letterbox).
void SetElementModeClearingFlag(PalCyclingGlyphElement* self, s32 mode)
{
    if (mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        self->flag = 0;
    }
    SetScreenElementMode(self, mode);
}
