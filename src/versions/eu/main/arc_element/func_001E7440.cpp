// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the fade and its time are at 0x570 and 0x574 (US 0x260, 0x264).

void SetArcFade(PalHeldItemSparkle* a0, s32 a1)
{
    if (a1 != a0->fade) {
        a0->fade = a1;
        a0->fadeSince = g_elapsedTime;
    }
}
