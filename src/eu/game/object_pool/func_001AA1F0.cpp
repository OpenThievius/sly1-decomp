// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: sets the element's place (its entry of g_elementPlaces) and index, the slide times
// 0.25 and the clock g_elapsedTime, sizes it to its own size and puts it at its hidden place; the
// fields sit 0x310 later than in US.
void SetScreenElementSize(PalScreenElement* self, f32 x, f32 y);

void InitScreenElement(PalScreenElement* self, s32 index)
{
    self->place = &g_elementPlaces.e[index];
    self->outTime = 0.25f;
    self->inTime = 0.25f;
    self->clock = &g_elapsedTime;
    self->index = index;
    SetScreenElementSize(self, self->w, self->h);
    self->x = self->hiddenX;
    self->y = self->hiddenY;
}
