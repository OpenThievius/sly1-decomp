// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: place, w and count are 0x310 later (0x528, 0x544, 0x570), and the line height is the first
// item's font's (0x578), where US reads the column's own.
void SetScreenElementSize(PalScreenElement* self, f32 a, f32 b);

void ResizeItemColumn(PalStackedCaptionGroup* self, s32 n, f32 x, f32 y)
{
    self->place->dx = x;
    self->place->dy = y;
    self->count = n;
    Font* q = self->items[0].font;
    SetScreenElementSize(self, self->w, (f32)q->height * q->sy * (f32)n);
    self->vt->setMode((ScreenElement*)self, 2);
}
