// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Sets the column to show itemCount items and resizes it to that many lines. PAL: place, w and
// count are 0x310 later (0x528, 0x544, 0x570), and the line height is the first item's font's
// (0x578), where US reads the column's own.
void SetScreenElementSize(PalScreenElement* self, f32 x, f32 y);

void ResizeItemColumn(PalStackedCaptionGroup* self, s32 itemCount, f32 x, f32 y)
{
    self->place->dx = x;
    self->place->dy = y;
    self->count = itemCount;
    Font* font = self->items[0].font;
    SetScreenElementSize(self, self->w, (f32)font->height * font->sy * (f32)itemCount);
    self->vt->setMode((ScreenElement*)self, SCREEN_ELEMENT_MODE_SHOWN);
}
