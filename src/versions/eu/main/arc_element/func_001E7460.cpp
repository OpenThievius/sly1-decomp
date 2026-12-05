// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the three object pointers are at 0x580, 0x584 and 0x588 (US 0x270, 0x274, 0x278).
void SetObjectTreeRecordsValue(PlacedObject* object, void* value);

// Takes hold of the arc's target: the object held so far goes back out of its parent's list
// (unless, in a cutscene caption, it is the special object), and the target goes into it, gets
// the arc as its tree records' value (not in a cutscene caption) and the arc's flag.
void ApplyArcTarget(PalHeldItemSparkle* self)
{
    PlacedObject* held = (PlacedObject*)self->current;
    if ((PlacedObject*)self->target == held) {
        return;
    }
    if (held != 0) {
        if (!(((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_CUTSCENE_CAPTION && held == (PlacedObject*)self->special)) {
            held->desc->removeFromParent(held);
        }
    }
    self->current = self->target;
    if (self->current != 0) {
        ((PlacedObject*)self->current)->desc->addToParent((PlacedObject*)self->current);
        if (((PalBinocucomScreen*)&g_binocucomScreen)->state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
            SetObjectTreeRecordsValue((PlacedObject*)self->current, self);
        }
        ((PlacedObject*)self->current)->flags |= ARC_HELD_OBJECT_FLAG;
    }
}
