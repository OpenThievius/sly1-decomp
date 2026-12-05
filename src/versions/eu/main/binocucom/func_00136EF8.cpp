// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the sequence pointer is at 0x5B0 (US 0x324).
void SetBinocucomState(PalBinocucomScreen* self, s32 mode);

void StartBinocucomScreen(PalBinocucomScreen* self)
{
    if (self->sequence != 0) {
        switch (((StepSequence*)self->sequence)->mode) {
        case SEQUENCE_MODE_CONVERSATION:
            SetBinocucomState(self, BINOCUCOM_STATE_CONVERSATION);
            break;
        case SEQUENCE_MODE_FRAMED_CAPTION:
            SetBinocucomState(self, BINOCUCOM_STATE_FRAMED_CAPTION);
            break;
        case SEQUENCE_MODE_CUTSCENE:
            SetBinocucomState(self, BINOCUCOM_STATE_CUTSCENE_CAPTION);
            break;
        }
        SetStepSequenceState((StepSequence*)self->sequence, SEQUENCE_STATE_RUNNING);
    } else {
        SetBinocucomState(self, BINOCUCOM_STATE_LOOK);
    }
}
