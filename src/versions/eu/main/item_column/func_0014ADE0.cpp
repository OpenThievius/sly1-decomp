// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Draws the column's items stacked downward from its position. PAL: the fields are 0x310 later,
// and the items 0x570 apart, the first at 0x574 (US 0x264, 0x260 apart).
void DrawItemColumn(PalStackedCaptionGroup* self)
{
    if (g_elementStack.count == 1) {
        f32 acc = self->y;
        s32 i;
        for (i = 0; i < self->count; i++) {
            PalButtonHintElement* item = &self->items[i];
            f32 saved = item->blend;
            f32 base = self->x;
            f32 scaled = saved * g_timeScale;
            item->y = acc;
            item->x = base;
            item->blend = scaled;
            item->vt->draw((ScreenElement*)item);
            item->blend = saved;
            acc += item->h;
        }
    }
}
