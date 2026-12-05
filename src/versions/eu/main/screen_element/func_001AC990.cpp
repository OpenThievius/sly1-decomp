// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// When a text is pending (0x570) and the mode asked is 0, sets the pending text (0x574) with
// func_eu_001AB2B0, clears the flag and slides in instead; then sets the mode.
void SetScreenElementWideText(PalScreenElement* self, u16* s);
void SetScreenElementMode(PalScreenElement* self, s32 mode);

void SetElementModeApplyingPendingText(PalPointerTextCaption* self, s32 mode)
{
    u16* v;

    if (self->pending != 0) {
        if (mode == 0) {
            v = self->pendingText;
            self->pending = 0;
            SetScreenElementWideText(self, v);
            mode = 1;
        }
    }
    SetScreenElementMode(self, mode);
}
