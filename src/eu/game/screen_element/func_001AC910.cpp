// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's SetElementTextAfterSlideOut: sets the 16-bit text at once when hidden (mode 0 at 0x560,
// SetScreenElementWideText), and in modes 1 to 3 with a different text (CompareWideStrings) keeps
// the pointer at 0x574, marks it pending at 0x570 and slides out first (setMode, 3).
s32 CompareWideStrings(u16* a, u16* b);
void SetScreenElementWideText(ScreenElement* self, u16* s);

void SetElementTextAfterSlideOut(PalPointerTextCaption* self, u16* text)
{
    switch (self->mode) {
    case SCREEN_ELEMENT_MODE_HIDDEN:
        SetScreenElementWideText(self, text);
        return;
    case SCREEN_ELEMENT_MODE_SLIDING_IN:
    case SCREEN_ELEMENT_MODE_SHOWN:
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        break;
    default:
        return;
    }
    if (CompareWideStrings(self->wideText, text) == 0) {
        return;
    }
    self->pendingText = text;
    self->pending = 1;
    self->vt->setMode((ScreenElement*)self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
}
