// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's object has its fields at 0x528, 0x560 and 0x578, and the height is 126.30508 where US has 125.4.

void SetArcMode(PalHeldItemSparkle* self, s32 value)
{
    s32 old = self->mode;
    SetScreenElementMode((ScreenElement*)self, value);
    if (old == value) return;
    if (old != 0) goto done;
    if (g_displayMode == 4) {
        self->place->dy = 0.0f;
        SetScreenElementSize((ScreenElement*)self, 640.0f, 360.0f);
    } else {
        self->place->dy = -20.0f;
        SetScreenElementSize((ScreenElement*)self, 160.0f, 126.305086f);
    }
done:
    if (value != 2) return;
    if (g_displayMode == 4) return;
    self->phase = -1;
    SetArcPhase(self, 3);
}
