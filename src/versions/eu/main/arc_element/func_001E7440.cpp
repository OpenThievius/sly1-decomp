// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the fade and its time are at 0x570 and 0x574 (US 0x260, 0x264).

// Sets the arc's fade direction and notes when it changed (WriteArcTickVertices fades from then).
void SetArcFade(PalHeldItemSparkle* self, s32 fade)
{
    if (fade != self->fade) {
        self->fade = fade;
        self->fadeSince = g_elapsedTime;
    }
}
