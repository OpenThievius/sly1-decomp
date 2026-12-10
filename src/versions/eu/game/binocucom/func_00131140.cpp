// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the object's fields are 0x28C later (targetZoom .. compassScroll at 0x58C .. 0x5A0).
void SetBinocucomSubject(PalBinocucomScreen* self, BaseObject* subject);

void ClearBinocucomScreen(PalBinocucomScreen* self)
{
    self->vt->setText((ScreenElement*)self, 0);
    SetBinocucomSubject(self, 0);
    self->targetZoom = 0;
    self->aimX = 0;
    self->aimY = 0;
    self->compassScroll = 0.4f;
}
