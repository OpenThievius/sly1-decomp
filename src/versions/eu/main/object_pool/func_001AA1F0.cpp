// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: sets the element's place (20-byte entries of D_eu_0026D810) and index, the slide times
// 0.25 and the clock D_eu_00262B68, sizes it to its own size and puts it at its hidden place; the
// fields sit 0x310 later than in US.
extern u8 D_eu_0026D810[];
extern u8 D_eu_00262B68[];
void SetScreenElementSize(PalScreenElement* self, f32 x, f32 y);

void InitScreenElement(PalScreenElement* self, s32 index)
{
    f32 hiddenX;
    f32 hiddenY;

    f32 slideTime = 0.25f;
    self->place = (ElementPlace*)(D_eu_0026D810 + index * 20);
    self->outTime = slideTime;
    self->inTime = slideTime;
    self->clock = (f32*)D_eu_00262B68;
    self->index = index;
    SetScreenElementSize(self, self->w, self->h);
    hiddenX = self->hiddenX;
    hiddenY = self->hiddenY;
    self->x = hiddenX;
    self->y = hiddenY;
}
