// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the size is at 0x1190 and the outline has 69 points instead of 57.
void GetArcVisibleRange(PalHeldItemSparkle* self, s32* first, s32* second) { s32 n = (s32)(self->size * 69.0f); s32 half = (69 - n) / 2; *first = half; *second = half + n; }
