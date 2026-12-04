// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the child pointer is at 0x5B0 (US 0x324).
void SetTextPanelState(PalCaptionBox* self, s32 mode);

void EndTextPanelState(PalCaptionBox* self)
{
    if (self->child != 0) {
        SetStepSequenceState((StepSequence*)self->child, 4);
    } else {
        SetTextPanelState(self, 0);
    }
}
