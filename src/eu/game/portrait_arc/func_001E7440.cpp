// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the fade and its time are at 0x570 and 0x574 (US 0x260, 0x264).

// Sets whether the arc's speaker is the one talking (ARC_FADE_SPEAKING), noting when
// (WriteArcTickVertices fades its ticks from then).
void SetArcFade(PalPortraitArc* self, s32 fade)
{
    if (fade != self->fade) {
        self->fade = fade;
        self->fadeSince = g_elapsedTime;
    }
}
