// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL: the hint glyph's owner is at 0x570 (US 0x260) and the Binocucom screen's sequence at 0x5B0 (US 0x324).
// The child stored through a packed view, as US's BinocucomScreenPacked does.
struct __attribute__((packed)) PalBinocucomScreenPacked { u8 pad0[0x5B0]; void* sequence; };

void SetStepSequenceState(StepSequence* self, s32 next)
{
    s32 previous = self->state;
    if (next == previous) {
        return;
    }
    switch (previous) {
    case SEQUENCE_STATE_HINT_SHOWN:
        // Give up the hint glyph.
        if (((PalHintGlyphElement*)&g_hintGlyphElement)->owner == self) {
            ((PalHintGlyphElement*)&g_hintGlyphElement)->owner = 0;
        }
        break;
    case SEQUENCE_STATE_WAITING:
        // Give Sly his control back.
        if (self->mode != SEQUENCE_MODE_FREE) {
            g_controlBlockingElementCount = g_controlBlockingElementCount - 1;
        }
        break;
    case SEQUENCE_STATE_RUNNING:
        // Record it as played, stop the voice, tell the script (event 0x15) and give back the
        // camera, the pad's select flag, the clip and the volume.
        *(s32*)self->playedSlot = 1;
        StopStreamVoice();
        TriggerScriptEvent(self, SCRIPT_EVENT_SEQUENCE_ENDED, 0, 0);
        if (self->mode == SEQUENCE_MODE_BINOCUCOM) {
            RemoveCameraControllers(g_camera, 0xF, 6, &g_camera->targetController, 0, 0);
            ReleasePadSelectFlag(g_currentWorld);
        }
        (void)PopStackValue(&g_camera->targetController);
        if ((self->waitFlags & STEP_WAIT_CLIP) != 0 && self->animationPlayer != 0) {
            StopAnimationPlayer(self->animationPlayer);
        }
        if (self->mode == SEQUENCE_MODE_BINOCUCOM && self->dimsVolume != 0) {
            f32 factor = 1.0f;
            SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 0, factor);
            SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 1, factor);
        }
        break;
    case SEQUENCE_STATE_CLOSING:
        // The caption is gone: the Binocucom screen forgets the sequence and turns off.
        ((PalBinocucomScreenPacked*)&g_binocucomScreen)->sequence = 0;
        SetBinocucomState(&g_binocucomScreen, BINOCUCOM_STATE_OFF);
        break;
    }
    switch (next) {
    case SEQUENCE_STATE_HINT_SHOWN:
        // Take the hint glyph from the sequence that shows it.
        if (((PalHintGlyphElement*)&g_hintGlyphElement)->owner != 0) {
            SetStepSequenceState(((PalHintGlyphElement*)&g_hintGlyphElement)->owner, SEQUENCE_STATE_IDLE);
        }
        ((PalHintGlyphElement*)&g_hintGlyphElement)->owner = self;
        self->state = next;
        break;
    case SEQUENCE_STATE_WAITING:
        // Hold Sly's control.
        if (self->mode != SEQUENCE_MODE_FREE) {
            g_controlBlockingElementCount = g_controlBlockingElementCount + 1;
        }
        self->state = next;
        break;
    case SEQUENCE_STATE_RUNNING:
        // From before the first step. On the Binocucom: its camera controller, the pad's select
        // flag, no subject yet and the volume dipped; otherwise the target camera, anchored on
        // cameraAnchorId in SEQUENCE_MODE_NORMAL.
        self->stepIndex = -1;
        self->waitFlags = 0;
        if (self->mode == SEQUENCE_MODE_BINOCUCOM) {
            PushStackValue(&g_camera->targetController, 4);
            PushCameraController(g_camera, 6, &g_camera->targetController, 0, 0);
            AcquirePadSelectFlag(g_currentWorld);
            SetBinocucomSubject(&g_binocucomScreen, 0);
            if (self->dimsVolume != 0) {
                f32 factor = SEQUENCE_DIMMED_VOLUME;
                SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 0, factor);
                SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 1, factor);
            }
        } else {
            PushStackValue(&g_camera->targetController, 3);
            if (self->mode == SEQUENCE_MODE_NORMAL) {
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
