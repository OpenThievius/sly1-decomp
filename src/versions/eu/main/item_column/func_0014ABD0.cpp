// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Initialiser of the item column: a screen element that owns four items, each initialised. PAL:
// the first item is 0x574 in and the items are 0x570 apart (US 0x264 and 0x260).
void InitScreenElement(PalScreenElement* self, s32 index);
void InitItemColumn(PalStackedCaptionGroup* self)
{
    u32 i;

    InitScreenElement(self, SCREEN_ELEMENT_STACKED_CAPTIONS);
    PalButtonHintElement* item = self->items;
    for (i = 0; i < 4; i++) {
        item->vt = &g_buttonHintElementMethods;
        // Read through a non-const view: retail loads the slot again after each store.
        ((ScreenElementMethods*)&g_buttonHintElementMethods)->init((ScreenElement*)item, SCREEN_ELEMENT_BUTTON_HINT);
        item++;
    }
}
