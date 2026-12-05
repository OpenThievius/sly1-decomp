// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's initialiser: sets four fields (other offsets than US) and calls the base initialiser.
void InitScreenElement(PalScreenElement* self, s32 index);
void InitBinocucomScreen(PalBinocucomScreen* self, s32 index)
{
    self->w = 640.0f;
    self->h = 468.610168f;
    self->charsPerSecond = 15.0f;
    self->textColor = 0x80FFFFFF;
    InitScreenElement(self, index);
}
