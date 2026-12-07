// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the aim at 0x590/0x594, and the center 66 above the middle of PAL's 468.6-unit screen.
void GetBinocucomReticleCenter(PalBinocucomScreen* self, f32* x, f32* y)
{
    *x = self->aimX + SCREEN_CENTER_X;
    *y = self->aimY + (PAL_SCREEN_HEIGHT / 2 - 66.0f);
}
