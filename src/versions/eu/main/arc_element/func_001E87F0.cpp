// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the special object is at 0x588 (US 0x278).

// Replaces the arc's special object, clearing flag bit 32 on the old one and setting it on the new
// one.
void SetArcSpecialObject(PalHeldItemSparkle* self, void* special)
{
    PlacedObject* old = (PlacedObject*)self->special;
    if (old != 0) {
        old->flags &= ~(1ULL << 32);
    }
    self->special = special;
    if (special != 0) {
        ((PlacedObject*)special)->flags |= (1ULL << 32);
    }
}
