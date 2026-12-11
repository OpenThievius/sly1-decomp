// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the sprint caption's state and pressed flag are at 0x570 and 0x57C (US 0x260, 0x26C).

// Triggers a step sequence; see the US definition.
void TriggerStepSequence(StepSequence* self)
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
    if (*self->playedSlot != 0) {
        state = (self->mode == SEQUENCE_MODE_CUTSCENE) ? self->state : SEQUENCE_STATE_REPLAY_OFFERED;
    } else {
        s32 count = self->extraPlayedSlotCount;
        if (count > 0) {
            for (s32 i = 0; i < count; i++) {
                if (*self->extraPlayedSlots[i] != 0) {
                    state = SEQUENCE_STATE_REPLAY_OFFERED;
                    break;
                }
            }
        }
    }
    SetStepSequenceState(self, state);
}
