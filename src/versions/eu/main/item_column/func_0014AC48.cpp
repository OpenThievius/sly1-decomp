// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's items start at 0x574, 0x570 apart; each is set up with SetScreenElementScale(0.5) where US
// writes its font's scale.
void SetupScreenElementText(PalScreenElement* self);
void SetScreenElementScale(PalScreenElement* self, f32 v);
void SetScreenElementSlideInTime(PalScreenElement* self, f32 v);
void SetScreenElementSlideOutTime(PalScreenElement* self, f32 v);
void SetScreenElementHoldTime(PalScreenElement* self, f32 v);

void SetupItemColumn(PalStackedCaptionGroup* self)
{
    PalButtonHintElement* e;
    u32 i;

    SetupScreenElementText(self);
    e = self->items;
    for (i = 0; i < 4; i++) {
        e->vt->setUp((ScreenElement*)e);
        e->frame = 0;
        SetScreenElementScale(e, 0.5f);
        SetScreenElementSlideInTime(e, 1.0f);
        SetScreenElementSlideOutTime(e, 1.0f);
        SetScreenElementHoldTime(e, 0.0f);
        e++;
    }
}
