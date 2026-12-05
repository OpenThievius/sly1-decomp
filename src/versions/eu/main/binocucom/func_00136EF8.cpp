// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the sequence pointer is at 0x5B0 (US 0x324).
void SetBinocucomState(PalBinocucomScreen* self, s32 mode);

void StartBinocucomScreen(PalBinocucomScreen* self)
{
    if (self->sequence != 0) {
        switch (((StepSequence*)self->sequence)->mode) {
        case 0:
            SetBinocucomState(self, BINOCUCOM_STATE_CONVERSATION);
            break;
        case 1:
            SetBinocucomState(self, BINOCUCOM_STATE_FRAMED_CAPTION);
            break;
        case 2:
            SetBinocucomState(self, BINOCUCOM_STATE_CUTSCENE_CAPTION);
            break;
        }
        SetStepSequenceState((StepSequence*)self->sequence, 3);
    } else {
        SetBinocucomState(self, BINOCUCOM_STATE_LOOK);
    }
}
