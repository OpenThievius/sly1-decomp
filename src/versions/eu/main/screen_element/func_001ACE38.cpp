// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's SetElementTextCopiedAfterSlideOut: sets the 16-bit text at once when hidden (mode 0,
// func_eu_001AB2B0); in modes 1 to 3 with a different text (func_eu_001E3100), or one already
// pending, copies it to the pending text at +0x574 (func_eu_001E3050), marks it pending at +0x570
// and slides out first (setMode, 3).
void SetScreenElementWideText(PalScreenElement* self, u16* s);
s32 CompareWideStrings(u16* a, u16* b);
u16* CopyWideString(u16* dst, u16* src);

void SetElementTextCopiedAfterSlideOut(PalCopiedTextCaption* self, u16* text)
{
    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        SetScreenElementWideText(self, text);
        return;
    }
    // nothing for a mode outside 0 to 3
    if (self->mode < 0) {
        return;
    }
    if (self->mode > SCREEN_ELEMENT_MODE_SLIDING_OUT) {
        return;
    }
    if (self->pending == 0) {
        if (CompareWideStrings(self->text, text) == 0) {
            return;
        }
    }
    self->pending = 1;
    if (text != 0) {
        CopyWideString(self->pendingText, text);
    } else {
        self->pendingText[0] = 0;
    }
    self->vt->setMode((ScreenElement*)self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
}
