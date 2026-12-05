// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the sprint caption's state and pressed flag sit at 0x570 and 0x57C (US 0x260, 0x26C).

void UpdateStepSequence(StepSequence* self, f32 dt)
{
    s32 interact[2]; // what Sly allows: [0] showing the hint, [1] starting it
    s32 nextState;
    SwitchedCollider* host;

    UpdatePlacedObject(self, dt);
    if (!(((PalSprintCaption*)&g_timerCaption)->state < 2 && ((PalSprintCaption*)&g_timerCaption)->pressed == 0 && IsStreamVoiceLocked() == 0 && g_screenFadeMode != SCREEN_FADE_MODE_FADING_OUT)) {
        s32 state = self->state;
        switch (state) {
        case SEQUENCE_STATE_WAITING:
        case SEQUENCE_STATE_HINT_SHOWN:
        case SEQUENCE_STATE_HINT_HIDDEN:
            SetStepSequenceState(self, SEQUENCE_STATE_IDLE);
            return;
        }
    }
    // Nothing while the base camera controller is on top; without Sly it may start.
    FillMemory(interact, 0, 8);
    host = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (IsTopCameraController(&g_camera->baseController) != 0) {
        interact[1] = 0;
        interact[0] = 0;
    } else if (host != 0) {
        host->desc05()->getInteractFlags(host, self, interact);
    } else {
        interact[1] = 1;
    }
    nextState = self->state;
    switch (nextState) {
    case SEQUENCE_STATE_IDLE:
        // Start a pending run when allowed.
        if (self->startPending != 0) {
            if (g_screenFadeMode == SCREEN_FADE_MODE_IDLE && interact[1] != 0) {
                self->startPending = 0;
                ChooseStepSequenceState(self);
                nextState = self->state;
            }
        }
        break;
    // The hint glyph shown or hidden as Sly allows; both time out. The gotos share retail's one
    // timeout block: an inline timeout test in each arm, and one merged case testing the state,
    // both change the jump table.
    case SEQUENCE_STATE_HINT_SHOWN:
        if (interact[0] == 0) {
            nextState = SEQUENCE_STATE_HINT_HIDDEN;
            break;
        }
        goto timeout;
    case SEQUENCE_STATE_HINT_HIDDEN:
        if (interact[0] != 0) {
            nextState = SEQUENCE_STATE_HINT_SHOWN;
            break;
        }
        goto timeout;
    case SEQUENCE_STATE_WAITING:
        // Show the text once no other sequence runs (skipping a running one that allows it);
        // time out while Sly does not allow it.
        if (interact[1] != 0) {
            StepSequence* active = g_activeStepSequence;
            if (active == 0) {
                ShowStepSequenceText(self, host);
                nextState = self->state;
            } else if (active != self) {
                if (active->otherSkipBlocked == 0 && active->state == SEQUENCE_STATE_RUNNING) {
                    SkipRemainingSteps(active);
                }
            }
            break;
        }
    timeout:
        if (g_gameClock.time - self->stateTime >= SEQUENCE_WAIT_TIMEOUT) nextState = SEQUENCE_STATE_IDLE;
        break;
    case SEQUENCE_STATE_RUNNING:
        // Past the last step, or on a fade-out, the Binocucom screen is popped (which closes it).
        if (self->mode != SEQUENCE_MODE_BINOCUCOM) {
            if (!(self->stepIndex < self->stepCount) || g_screenFadeMode == SCREEN_FADE_MODE_FADING_OUT) {
                PopStackElement(&g_elementStack);
                nextState = self->state;
            }
        }
        break;
    case SEQUENCE_STATE_CLOSING:
        // Idle once the captions are gone.
        if (D_00270B30 == 0) {
            if (D_002717A8 == 0) nextState = SEQUENCE_STATE_IDLE;
        }
        break;
    }
    SetStepSequenceState(self, nextState);
    switch (self->state) {
    case SEQUENCE_STATE_IDLE:
    case SEQUENCE_STATE_WAITING:
    case SEQUENCE_STATE_STOPPED:
    case SEQUENCE_STATE_CLOSING:
    case SEQUENCE_STATE_HINT_SHOWN:
    case SEQUENCE_STATE_HINT_HIDDEN:
        break;
    case SEQUENCE_STATE_RUNNING:
        RunStepSequence(self);
        break;
    }
}
