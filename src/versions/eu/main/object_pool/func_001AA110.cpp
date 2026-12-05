// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: walks the 37 elements of g_screenElements and calls slot 10 of each whose mode (0x560, US 0x250)
// is set, when the slot is filled.
void QueueEachScreenElementDraw(void)
{
    PalScreenElement** slot = (PalScreenElement**)g_screenElements;
    s32 n = 0x24;
    do {
        PalScreenElement* element = *slot;
        n--;
        if (element->mode != 0) {
            ElementFn fn = element->vt->queueDraw;
            if (fn != 0) {
                fn((ScreenElement*)element);
            }
        }
        slot++;
    } while (n >= 0);
}
