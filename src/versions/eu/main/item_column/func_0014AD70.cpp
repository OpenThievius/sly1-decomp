// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Updates the column's slide and then that of each item shown. PAL: count is at 0x570 and the
// items start at 0x574, 0x570 apart (US 0x260, 0x264, 0x260).
void UpdateScreenElementSlide(PalScreenElement* self);

void UpdateItemColumnSlide(PalStackedCaptionGroup* self)
{
    UpdateScreenElementSlide(self);
    for (s32 i = 0; i < self->count; i++) {
        PalButtonHintElement* item = &self->items[i];
        item->vt->updateSlide((ScreenElement*)item);
    }
}
