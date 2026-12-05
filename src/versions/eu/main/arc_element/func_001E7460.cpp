// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the three object pointers are at 0x580, 0x584 and 0x588 (US 0x270, 0x274, 0x278).
void SetObjectTreeRecordsValue(PlacedObject* object, void* value);

// Makes the arc's target its current object: the old one gets its method 3 (unless it is the
// special object in display mode 4), the new one its method 2, the tree-records value (not in mode
// 4) and flag bit 32 of its flags.
void ApplyArcTarget(PalHeldItemSparkle* self)
{
    PlacedObject* cur = (PlacedObject*)self->current;
    if ((PlacedObject*)self->target == cur) {
        return;
    }
    if (cur != 0) {
        if (!(g_displayMode == 4 && cur == (PlacedObject*)self->special)) {
            cur->desc->removeFromParent(cur);
        }
    }
    self->current = self->target;
    if (self->current != 0) {
        ((PlacedObject*)self->current)->desc->addToParent((PlacedObject*)self->current);
        if (g_displayMode != 4) {
            SetObjectTreeRecordsValue((PlacedObject*)self->current, self);
        }
        ((PlacedObject*)self->current)->flags |= 0x100000000UL;
    }
}
