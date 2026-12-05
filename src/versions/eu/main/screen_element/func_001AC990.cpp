// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// When a text is pending (0x570) and the mode asked is 0, sets the pending text (0x574) with
// func_eu_001AB2B0, clears the flag and slides in again instead; then sets the mode.
void SetScreenElementWideText(PalScreenElement* self, u16* s);
void SetScreenElementMode(PalScreenElement* self, s32 mode);

void SetElementModeApplyingPendingText(PalPointerTextCaption* self, s32 mode)
{
    u16* pending;

    if (self->pending != 0) {
        if (mode == SCREEN_ELEMENT_MODE_HIDDEN) {
            pending = self->pendingText;
            self->pending = 0;
            SetScreenElementWideText(self, pending);
            mode = SCREEN_ELEMENT_MODE_SLIDING_IN;
        }
    }
    SetScreenElementMode(self, mode);
}
