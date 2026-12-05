// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the sequence pointer is at 0x5B0 (US 0x324).
void SetBinocucomState(PalBinocucomScreen* self, s32 mode);

void EndBinocucomScreen(PalBinocucomScreen* self)
{
    if (self->sequence != 0) {
        SetStepSequenceState((StepSequence*)self->sequence, SEQUENCE_STATE_CLOSING);
    } else {
        SetBinocucomState(self, BINOCUCOM_STATE_OFF);
    }
}
