// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the child pointer is at 0x5B0 (US 0x324).
void SetTextPanelState(PalCaptionBox* self, s32 mode);

void ChooseTextPanelState(PalCaptionBox* self)
{
    if (self->child != 0) {
        switch (((StepSequence*)self->child)->mode2D0) {
        case 0:
            SetTextPanelState(self, 2);
            break;
        case 1:
            SetTextPanelState(self, 3);
            break;
        case 2:
            SetTextPanelState(self, 4);
            break;
        }
        SetStepSequenceState((StepSequence*)self->child, 3);
    } else {
        SetTextPanelState(self, 1);
    }
}
