// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the first item is 0x574 in and the items are 0x570 apart (US 0x264 and 0x260).
void InitScreenElement(PalScreenElement* self, s32 index);
void InitItemColumn(PalStackedCaptionGroup* self)
{
    u32 n;

    InitScreenElement(self, 0x20);
    PalButtonHintElement* e = self->items;
    for (n = 0; n < 4; n++) {
        e->vt = &g_buttonHintElementMethods;
        // Read through a non-const view: retail loads the slot again after each store.
        ((ScreenElementMethods*)&g_buttonHintElementMethods)->init((ScreenElement*)e, 0x12);
        e++;
    }
}
