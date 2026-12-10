// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the size is at 0x1190 and the outline has 69 points instead of 57.
// The first and one-past-last of the arc's points that are shown: the middle `size` (0 to 1) of
// them.
void GetArcVisibleRange(PalHeldItemSparkle* self, s32* first, s32* last)
{
    s32 shown = (s32)(self->size * PAL_ARC_POINT_COUNT);
    s32 start = (PAL_ARC_POINT_COUNT - shown) / 2;
    *first = start;
    *last = start + shown;
}

