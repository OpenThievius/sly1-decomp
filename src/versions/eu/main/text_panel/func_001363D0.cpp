// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the child pointer is at 0x5B0 (US 0x324).
void ResetScreenElement(PalScreenElement* self);

void ResetTextPanel(PalCaptionBox* self)
{
    ResetScreenElement(self);
    if (self->child != 0) {
        SetStepSequenceState((StepSequence*)self->child, 2);
    }
}
