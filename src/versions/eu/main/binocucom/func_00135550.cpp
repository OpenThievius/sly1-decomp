// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL: the mode at 0x560 (US 0x250); the rest is US's (FrozenAnimations, binocucom.cpp).
void SetScreenElementMode(PalScreenElement* self, s32 value);

void SetBinocucomScreenMode(PalBinocucomScreen* self, s32 mode)
{
    if (mode == self->mode) {
        return;
    }
    if (self->mode == 0) {
        FrozenAnimations::SetSpeed(0.0f);
    }
    if (mode == 0) {
        FrozenAnimations::SetSpeed(1.0f);
    }
    SetScreenElementMode(self, mode);
}
