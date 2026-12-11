// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the three object pointers are at 0x580, 0x584 and 0x588 (US 0x270, 0x274, 0x278).
void SetObjectTreeRecordsValue(PlacedObject* object, void* value);

// Makes the arc's target the speaker it shows: the one shown so far goes back out of its parent's
// list (unless, in a cutscene caption, it is the special object), and the target goes into it,
// gets the arc as its tree records' value (not in a cutscene caption) and the arc's flag.
void ApplyArcTarget(PalPortraitArc* self)
{
    PlacedObject* previous = self->current;
    if (self->target == previous) {
        return;
    }
    if (previous != 0) {
        if (!(((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_CUTSCENE_CAPTION && previous == self->special)) {
            previous->desc->removeFromParent(previous);
        }
    }
    self->current = self->target;
    if (self->current != 0) {
        self->current->desc->addToParent(self->current);
        if (((PalBinocucomScreen*)&g_binocucomScreen)->state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
            SetObjectTreeRecordsValue(self->current, self);
        }
        ((PlacedObject*)self->current)->flags |= PLACED_FLAG_HIDDEN;
    }
}
