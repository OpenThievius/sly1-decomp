// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Draws the column's items stacked downward from its position. PAL: the fields are 0x310 later,
// and the items 0x570 apart, the first at 0x574 (US 0x264, 0x260 apart).
void DrawItemColumn(PalStackedCaptionGroup* self)
{
    if (g_elementStack.count == 1) {
        f32 itemTop = self->y;
        s32 i;
        for (i = 0; i < self->count; i++) {
            PalButtonHintElement* item = &self->items[i];
            f32 savedBlend = item->blend;
            f32 columnX = self->x;
            f32 scaledBlend = savedBlend * g_timeScale;
            item->y = itemTop;
            item->x = columnX;
            item->blend = scaledBlend;
            item->vt->draw((ScreenElement*)item);
            item->blend = savedBlend;
            itemTop += item->h;
        }
    }
}
