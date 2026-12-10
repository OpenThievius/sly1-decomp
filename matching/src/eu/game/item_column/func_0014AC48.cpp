// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Sets the column up: its text, then each of its four items. PAL's items start at 0x574, 0x570
// apart; each is set up with SetScreenElementScale(0.5) where US writes its font's scale.
void SetupScreenElementText(PalScreenElement* self);
void SetScreenElementScale(PalScreenElement* self, f32 v);
void SetScreenElementSlideInTime(PalScreenElement* self, f32 v);
void SetScreenElementSlideOutTime(PalScreenElement* self, f32 v);
void SetScreenElementHoldTime(PalScreenElement* self, f32 v);

void SetupItemColumn(PalStackedCaptionGroup* self)
{
    PalButtonHintElement* item;
    u32 i;

    SetupScreenElementText(self);
    item = self->items;
    for (i = 0; i < 4; i++) {
        item->vt->setUp((ScreenElement*)item);
        item->frame = 0;
        SetScreenElementScale(item, 0.5f);
        SetScreenElementSlideInTime(item, 1.0f);
        SetScreenElementSlideOutTime(item, 1.0f);
        SetScreenElementHoldTime(item, 0.0f);
        item++;
    }
}
