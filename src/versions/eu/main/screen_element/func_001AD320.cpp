// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's SetElementModeApplyingCopiedText: a pending text (0x570) is applied when the mode asked is
// 0, which slides in instead; a mode 0 ends the announcement (0x974); then sets the mode.
void SetScreenElementWideText(PalScreenElement* self, u16* s);
void SetScreenElementMode(PalScreenElement* self, s32 mode);

void SetElementModeApplyingCopiedText(PalCopiedTextCaption* self, s32 flag)
{
    if (self->pending != 0 && flag == 0) {
        self->pending = 0;
        SetScreenElementWideText(self, self->pendingText);
        flag = 1;
    }
    if (flag == 0) {
        self->announce = 0;
    }
    SetScreenElementMode(self, flag);
}
