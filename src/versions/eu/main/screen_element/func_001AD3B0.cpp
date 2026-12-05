// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Drops the copied text waiting (0x570) when the element is sliding out (mode 3 at 0x560);
// otherwise hides the element.
void HideScreenElement(PalScreenElement* self);
void HideElementOrDropCopiedText(PalCopiedTextCaption* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT) {
        if (self->pending != 0) {
            self->pending = 0;
            return;
        }
    }
    HideScreenElement(self);
}
