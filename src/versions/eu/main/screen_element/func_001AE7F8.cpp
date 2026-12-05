// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the flag is at 0x570 (US 0x260).
void SetScreenElementMode(PalScreenElement* self, s32 mode);

// Sets the element's mode; a mode of 0 also clears the element's flag.
void SetElementModeClearingFlag(PalCyclingGlyphElement* self, s32 flag)
{
    if (flag == 0) {
        self->flag = 0;
    }
    SetScreenElementMode(self, flag);
}
