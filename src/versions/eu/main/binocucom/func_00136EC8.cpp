// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the stick offset at 0x590/0x594 and y offset 168.305f
void GetBinocucomReticleCenter(PalBinocucomScreen* self, f32* x, f32* y)
{
    *x = self->aimX + 320.0f;
    *y = self->aimY + 168.30508422851562f;
}
