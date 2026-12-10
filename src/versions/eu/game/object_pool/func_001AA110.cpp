// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: walks the 37 elements of g_screenElements and calls slot 10 of each whose mode (0x560, US 0x250)
// is set, when the slot is filled.
void QueueEachScreenElementDraw(void)
{
    for (s32 i = 0; i < SCREEN_ELEMENT_COUNT; i++) {
        PalScreenElement* element = ((PalScreenElement**)g_screenElements)[i];
        if (element->mode != 0) {
            ElementFn queueDraw = element->vt->queueDraw;
            if (queueDraw != 0) {
                queueDraw((ScreenElement*)element);
            }
        }
    }
}
