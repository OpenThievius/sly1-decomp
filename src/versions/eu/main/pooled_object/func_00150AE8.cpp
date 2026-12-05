// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the sprint caption's state and pressed flag sit at 0x570 and 0x57C (US 0x260, 0x26C).

void UpdateStepSequence(StepSequence* self, f32 dt)
{
    s32 interact[2];
    s32 nextState;
    SwitchedCollider* host;

    UpdatePlacedObject(self, dt);
    if (!(((PalSprintCaption*)&g_timerCaption)->state < 2 && ((PalSprintCaption*)&g_timerCaption)->pressed == 0 && IsStreamVoiceLocked() == 0 && g_screenFadeMode != SCREEN_FADE_MODE_FADING_OUT)) {
        s32 st = self->state;
        switch (st) {
        case 1:
        case 5:
        case 6:
            SetStepSequenceState(self, 0);
            return;
        }
    }
    // What the active collider (Sly) allows: interact[0] to show the hint, [1] to start.
    FillMemory(interact, 0, 8);
    host = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (IsTopCameraController(&(g_camera)->baseController) != 0) {
        interact[1] = 0;
        interact[0] = 0;
    } else if (host != 0) {
        host->desc05()->getInteractFlags(host, self, interact);
    } else {
        interact[1] = 1;
    }
    nextState = self->state;
    switch (nextState) {
    case 0:
        if (self->startPending != 0) {
            if (g_screenFadeMode == SCREEN_FADE_MODE_IDLE && interact[1] != 0) {
                self->startPending = 0;
                ChooseStepSequenceState(self);
                nextState = self->state;
            }
        }
        break;
    case 5:
        if (interact[0] == 0) {
            nextState = 6;
            break;
        }
        goto timer;
    case 6:
        if (interact[0] != 0) {
            nextState = 5;
            break;
        }
        goto timer;
    case 1:
        if (interact[1] != 0) {
            StepSequence* active = g_activeStepSequence;
            if (active == 0) {
                ShowStepSequenceText(self, host);
                nextState = self->state;
            } else if (active != self) {
                if (active->otherSkipBlocked == 0 && active->state == 3) {
                    SkipRemainingSteps(active);
                }
            }
            break;
        }
    timer:
        if (g_gameClock.time - self->stateTime >= 5.0f) nextState = 0;
        break;
    case 3:
        if (self->mode != 2) {
            if (!(self->stepIndex < self->stepCount) || g_screenFadeMode == SCREEN_FADE_MODE_FADING_OUT) {
                PopStackElement(&g_elementStack);
                nextState = self->state;
            }
        }
        break;
    case 4:
        if (D_00270B30 == 0) {
            if (D_002717A8 == 0) nextState = 0;
        }
        break;
    }
    SetStepSequenceState(self, nextState);
    switch (self->state) {
    case 0:
    case 1:
    case 2:
    case 4:
    case 5:
    case 6:
        break;
    case 3:
        RunStepSequence(self);
        break;
    }
}
