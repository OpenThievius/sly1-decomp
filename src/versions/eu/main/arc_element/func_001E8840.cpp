// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the four fields are at 0x578, 0x580, 0x584 and 0x1190 (US 0x268, 0x270, 0x274, 0xC70).

// Resets the arc element: no size, nothing held or targeted, gone.
void ResetArc(PalHeldItemSparkle* self)
{
    ResetScreenElement((ScreenElement*)self);
    self->size = 0;
    self->current = 0;
    self->target = 0;
    self->phase = ARC_PHASE_GONE;
}
