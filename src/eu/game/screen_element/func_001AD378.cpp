// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Shows the element, except that sliding out (mode 3 at 0x560) with a copied text waiting (0x570)
// it does nothing.
void ShowScreenElement(ScreenElement* self);

void ShowElementUnlessCopiedTextPending(CopiedTextCaption* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT) {
        if (self->pending != 0) {
            return;
        }
    }
    ShowScreenElement(self);
}
