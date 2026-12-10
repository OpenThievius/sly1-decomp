// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's initializer: sets four fields (other offsets than US) and calls the base initializer.
void InitScreenElement(PalScreenElement* self, s32 index);
void InitBinocucomScreen(PalBinocucomScreen* self, s32 index)
{
    self->w = SCREEN_WIDTH;
    self->h = PAL_SCREEN_HEIGHT;
    self->charsPerSecond = 15.0f;
    self->textColor = 0x80FFFFFF;
    InitScreenElement(self, index);
}
