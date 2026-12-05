// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the sprint caption's state and pressed flag are at 0x570 and 0x57C (US 0x260, 0x26C).

// Triggers a step sequence; see the US definition.
void ChooseStepSequenceState(StepSequence* self)
{
    PalSprintCaption* timer = (PalSprintCaption*)&g_timerCaption;
    if (timer->state >= 2 || timer->pressed != 0)
        return;
    if (IsStreamVoiceLocked() != 0)
        return;
    if (g_screenFadeMode == SCREEN_FADE_MODE_FADING_OUT)
        return;
    if (self == g_activeStepSequence)
        return;
    s32 state = SEQUENCE_STATE_WAITING;
    if (*(s32*)self->playedSlot != 0) {
        state = (self->mode == SEQUENCE_MODE_BINOCUCOM) ? self->state : SEQUENCE_STATE_HINT_SHOWN;
    } else {
        s32 count = self->extraTargetCount;
        if (count > 0) {
            for (s32 i = 0; i < count; i++) {
                if (*(s32*)self->extraTargets[i] != 0) {
                    state = SEQUENCE_STATE_HINT_SHOWN;
                    break;
                }
            }
        }
    }
    SetStepSequenceState(self, state);
}
