// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the fields are 0x310 later, and the items 0x570 apart, the first at 0x574 (US 0x264, 0x260 apart).
void DrawItemColumn(PalStackedCaptionGroup* self)
{
    if (g_elementStack.count == 1) {
        f32 acc = self->y;
        s32 i;
        for (i = 0; i < self->count; i++) {
            PalButtonHintElement* e = &self->items[i];
            f32 saved = e->blend;
            f32 base = self->x;
            f32 scaled = saved * g_timeScale;
            e->y = acc;
            e->x = base;
            e->blend = scaled;
            e->vt->draw((ScreenElement*)e);
            e->blend = saved;
            acc += e->h;
        }
    }
}
