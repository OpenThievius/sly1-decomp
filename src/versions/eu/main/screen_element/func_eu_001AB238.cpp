// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Only in PAL: sets the element's text from an 8-bit string: a string that is set and not empty is
// widened into the text at +0x8, otherwise the text is cleared; then the element's setText (slot 8)
// is called with the 16-bit text.
extern "C" s32 GetStringLength(const char* s);
void CopyStringToWide(u16* dst, const char* s);

void SetScreenElementByteText(PalScreenElement* self, const char* s)
{
    if (s != 0) {
        if (GetStringLength(s) != 0) {
            CopyStringToWide(self->text, s);
            goto call;
        }
    }
    self->text[0] = 0;
call:
    self->vt->setText((ScreenElement*)self, (const char*)self->text);
}
