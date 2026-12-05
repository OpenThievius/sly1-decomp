// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Gives the column and each of its four items the new clock. PAL: the first item is 0x574 in and
// the items are 0x570 apart (US 0x264 and 0x260).
void SetScreenElementClock(PalScreenElement* self, f32* clock);
void UpdateItemColumn(PalStackedCaptionGroup* self, f32* clock)
{
    SetScreenElementClock(self, clock);
    PalButtonHintElement* item = self->items;
    for (u32 i = 0; i < 4; i++) {
        item->vt->setClock((ScreenElement*)item, clock);
        item++;
    }
}
