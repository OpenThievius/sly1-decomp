// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the special object is at 0x588 (US 0x278).

// Replaces the arc's special object (the one a cutscene caption places the held object by),
// moving the arc's flag from the old one to the new one.
void SetArcSpecialObject(PalHeldItemSparkle* self, void* special)
{
    PlacedObject* old = (PlacedObject*)self->special;
    if (old != 0) {
        old->flags &= ~ARC_HELD_OBJECT_FLAG;
    }
    self->special = special;
    if (special != 0) {
        ((PlacedObject*)special)->flags |= ARC_HELD_OBJECT_FLAG;
    }
}
