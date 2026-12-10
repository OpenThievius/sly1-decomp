// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Drops the pending text (0x570) when the element is sliding out (mode 3 at 0x560) and one is
// pending; otherwise hides the element.
void HideScreenElement(PalScreenElement* self);

void HideElementOrDropPendingText(PalPointerTextCaption* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && self->pending != 0) {
        self->pending = 0;
    } else {
        HideScreenElement(self);
    }
}
