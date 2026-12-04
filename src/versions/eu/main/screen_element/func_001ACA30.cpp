// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Shows the element unless it is sliding out (mode 3 at 0x560) with a text pending (0x570).
void ShowScreenElement(PalScreenElement* self);

void ShowElementUnlessTextPending(PalPointerTextCaption* self)
{
    if (self->mode != 3 || self->pending == 0) {
        ShowScreenElement(self);
    }
}
