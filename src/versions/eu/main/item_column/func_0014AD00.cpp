// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the first item is 0x574 in and the items are 0x570 apart (US 0x264 and 0x260).
void SetScreenElementClock(PalScreenElement* self, f32* clock);
void UpdateItemColumn(PalStackedCaptionGroup* self, f32* clock)
{
    SetScreenElementClock(self, clock);
    PalButtonHintElement* e = self->items;
    for (u32 i = 0; i < 4; i++) {
        e->vt->setClock((ScreenElement*)e, clock);
        e++;
    }
}
