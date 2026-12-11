// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL: the replay prompt's owner is at 0x570 (US 0x260) and the Binocucom screen's sequence at 0x5B0 (US 0x324).
// The Binocucom screen seen as its sequence word alone, stored unaligned (as US's BinocucomScreenPacked).
struct __attribute__((packed)) PalBinocucomScreenPacked { u8 pad0[0x5B0]; void* sequence; };

void SetStepSequenceState(StepSequence* self, s32 next)
{
    s32 previous = self->state;
    if (next == previous) {
        return;
    }
    switch (previous) {
    case SEQUENCE_STATE_REPLAY_OFFERED:
        // Give up the replay prompt.
        if (((PalReplayPromptElement*)&g_replayPromptElement)->owner == self) {
            ((PalReplayPromptElement*)&g_replayPromptElement)->owner = 0;
        }
        break;
    case SEQUENCE_STATE_WAITING:
        // Give Sly his control back.
        if (self->mode != SEQUENCE_MODE_FRAMED_CAPTION) {
            g_waitingSequenceCount--;
        }
        break;
    case SEQUENCE_STATE_RUNNING:
        // Record it as played, stop the voice, tell the script (event 0x15) and give back the
        // camera, the scene pad flag, the clip and the volume.
        *self->playedSlot = 1;
        StopStreamVoice();
        TriggerScriptEvent(self, SCRIPT_EVENT_SEQUENCE_ENDED, 0, 0);
        if (self->mode == SEQUENCE_MODE_CUTSCENE) {
            RemoveCameraControllers(g_camera, CAMERA_MATCH_KEY | CAMERA_MATCH_CONTROLLER | CAMERA_MATCH_TARGET | CAMERA_MATCH_ARGUMENT, CAMERA_KEY_TARGET, &g_camera->targetController, 0, 0);
            ReleasePadSelectFlag(g_currentWorld);
        }
        PopStackValue(&g_camera->targetController);
        if ((self->waitFlags & STEP_WAIT_CLIP) != 0 && self->animationPlayer != 0) {
            StopAnimationPlayer(self->animationPlayer);
        }
        if (self->mode == SEQUENCE_MODE_CUTSCENE && self->dimsVolume != 0) {
            SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 0, 1.0f);
            SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 1, 1.0f);
        }
        break;
    case SEQUENCE_STATE_CLOSING:
        // The portraits are gone: the Binocucom screen forgets the sequence and turns off.
        ((PalBinocucomScreenPacked*)&g_binocucomScreen)->sequence = 0;
        SetBinocucomState(&g_binocucomScreen, BINOCUCOM_STATE_OFF);
        break;
    }
    switch (next) {
    case SEQUENCE_STATE_REPLAY_OFFERED:
        // Take the replay prompt from the sequence it offers.
        if (((PalReplayPromptElement*)&g_replayPromptElement)->owner != 0) {
            SetStepSequenceState(((PalReplayPromptElement*)&g_replayPromptElement)->owner, SEQUENCE_STATE_IDLE);
        }
        ((PalReplayPromptElement*)&g_replayPromptElement)->owner = self;
        self->state = next;
        break;
    case SEQUENCE_STATE_WAITING:
        // Hold Sly's control.
        if (self->mode != SEQUENCE_MODE_FRAMED_CAPTION) {
            g_waitingSequenceCount++;
        }
        self->state = next;
        break;
    case SEQUENCE_STATE_RUNNING:
        // From before the first step. A cutscene takes the camera (the target controller in its
        // close-up mode), holds the player (the scene pad flag), has no subject yet and dips the
        // volume; the others leave the target camera in its look-at mode, which a conversation
        // anchors on cameraAnchorId (Sly looks through the Binocucom).
        self->stepIndex = -1;
        self->waitFlags = 0;
        if (self->mode == SEQUENCE_MODE_CUTSCENE) {
            PushStackValue(&g_camera->targetController, TARGET_CAMERA_MODE_CLOSE_UP);
            PushCameraController(g_camera, CAMERA_KEY_TARGET, &g_camera->targetController, 0, 0);
            AcquirePadSelectFlag(g_currentWorld);
            SetBinocucomSubject(&g_binocucomScreen, 0);
            if (self->dimsVolume != 0) {
                SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 0, SEQUENCE_DIMMED_VOLUME);
                SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 1, SEQUENCE_DIMMED_VOLUME);
            }
        } else {
            PushStackValue(&g_camera->targetController, TARGET_CAMERA_MODE_LOOK_AT);
            if (self->mode == SEQUENCE_MODE_CONVERSATION) {
                if (self->cameraAnchorId != -1) {
                    g_camera->targetController.anchorObject = FindFirstObjectByIdMode4(self->world, self->cameraAnchorId, 0);
                } else {
                    g_camera->targetController.anchorObject = 0;
                }
            }
        }
        self->state = next;
        break;
    case SEQUENCE_STATE_CLOSING:
        // Clear both portrait arcs.
        SetArcTarget(&g_leftArcElement, 0);
        SetArcSpecialObject(&g_leftArcElement, 0);
        SetArcTarget(&g_rightArcElement, 0);
        SetArcSpecialObject(&g_rightArcElement, 0);
        self->state = next;
        break;
    default:
        self->state = next;
        break;
    }
    self->stateTime = g_gameClock.time;
}
