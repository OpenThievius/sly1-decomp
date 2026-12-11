// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's SetElementTextCopiedAfterSlideOut: sets the 16-bit text at once when hidden (mode 0,
// SetScreenElementWideText); in modes 1 to 3 with a different text (CompareWideStrings), or one
// already pending, copies it to the pending text at +0x574 (CopyWideString), marks it pending at
// +0x570 and slides out first (setMode, 3).
void SetScreenElementWideText(ScreenElement* self, u16* s);
s32 CompareWideStrings(u16* a, u16* b);
void* CopyWideString(void* dst, const u16* src);

void SetElementTextCopiedAfterSlideOut(CopiedTextCaption* self, u16* text)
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
    if (self->pending == 0 && CompareWideStrings(self->wideText, text) == 0) {
        return;
    }
    self->pending = 1;
    if (text != 0) {
        CopyWideString(self->pendingText, text);
    } else {
        self->pendingText[0] = 0;
    }
    self->vt->setMode((ScreenElement*)self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
}
