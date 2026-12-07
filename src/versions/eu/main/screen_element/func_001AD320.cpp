// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's SetElementModeApplyingCopiedText: a pending text (0x570) is applied when the mode asked is
// 0, which slides in instead; a mode 0 ends the announcement (0x974); then sets the mode.
void SetScreenElementWideText(PalScreenElement* self, u16* s);
void SetScreenElementMode(PalScreenElement* self, s32 mode);

void SetElementModeApplyingCopiedText(PalCopiedTextCaption* self, s32 mode)
{
    if (self->pending != 0 && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        self->pending = 0;
        SetScreenElementWideText(self, self->pendingText);
        mode = SCREEN_ELEMENT_MODE_SLIDING_IN;
    }
    if (mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        self->announce = 0;
    }
    SetScreenElementMode(self, mode);
}
