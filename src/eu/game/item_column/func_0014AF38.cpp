// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Sets an item's text, resizes the column to its widest item and shows the item for the hold time
// less its slides. PAL: 50 Hz (a hold of 1/50 s, not 1/60), the entries are 0x570 apart from
// 0x574, and the text goes through a PAL-only lookup (GetTextTableEntry) in place of US's
// underscore-to-space loop.

const char* GetTextTableEntry(s32 i);

void PostItemColumnEntry(PalStackedCaptionGroup* self, s32 index, char* text, f32 hold)
{
    PalButtonHintElement* item = &self->items[index];
    item->vt->setText((ScreenElement*)item, GetTextTableEntry((s32)text));
    f32 width = 0.0f;
    for (s32 i = 0; i < self->count; i++) {
        width = self->items[i].w >? width;
    }
    Font* font = self->items[0].font;
    SetScreenElementSize(self, width, (f32)font->height * font->sy * (f32)self->count);
    if (hold != 0.0f) {
        item = &self->items[index];
        hold -= item->vt->slideInTime((ScreenElement*)item) + item->vt->slideOutTime((ScreenElement*)item);
        if (hold <= 0.0f) {
            hold = 1.0f / 50.0f;
        }
        SetScreenElementHoldTime((ScreenElement*)item, hold);
        item->vt->show((ScreenElement*)item);
    }
}
