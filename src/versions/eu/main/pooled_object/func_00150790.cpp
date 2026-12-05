// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL: the hint glyph's owner is at 0x570 (US 0x260) and the Binocucom screen's sequence at 0x5B0 (US 0x324).
// The child stored through a packed view, as US's BinocucomScreenPacked does.
struct __attribute__((packed)) PalBinocucomScreenPacked { u8 pad0[0x5B0]; void* sequence; };

void SetStepSequenceState(StepSequence* self, s32 next)
{
    s32 cur = self->state;
    if (next == cur) {
        return;
    }
    // Undo the old state.
    switch (cur) {
    case 5:
        if (((PalHintGlyphElement*)&g_hintGlyphElement)->owner == self) {
            ((PalHintGlyphElement*)&g_hintGlyphElement)->owner = 0;
        }
        break;
    case 1:
        if (self->mode != cur) {
            g_controlBlockingElementCount = g_controlBlockingElementCount - 1;
        }
        break;
    case 3:
        *(s32*)self->playedSlot = 1;
        StopStreamVoice();
        TriggerScriptEvent(self, 0x15, 0, 0);
        if (self->mode == 2) {
            RemoveCameraControllers(g_camera, 0xF, 6, &g_camera->targetController, 0, 0);
            ReleasePadSelectFlag(g_currentWorld);
        }
        (void)PopStackValue(&g_camera->targetController);
        if ((self->waitFlags & 0x10) != 0 && self->animationPlayer != 0) {
            StopAnimationPlayer(self->animationPlayer);
        }
        if (self->mode == 2 && self->dimsVolume != 0) {
            f32 factor = 1.0f;
            SetVolumeChannelFactor(9, 0, factor);
            SetVolumeChannelFactor(9, 1, factor);
        }
        break;
    case 4:
        ((PalBinocucomScreenPacked*)&g_binocucomScreen)->sequence = 0;
        SetBinocucomState(&g_binocucomScreen, BINOCUCOM_STATE_OFF);
        break;
    }
    // Set up the new one.
    switch (next) {
    case 5:
        if (((PalHintGlyphElement*)&g_hintGlyphElement)->owner != 0) {
            SetStepSequenceState(((PalHintGlyphElement*)&g_hintGlyphElement)->owner, 0);
        }
        ((PalHintGlyphElement*)&g_hintGlyphElement)->owner = self;
        self->state = next;
        break;
    case 1:
        if (self->mode != next) {
            g_controlBlockingElementCount = g_controlBlockingElementCount + 1;
        }
        self->state = next;
        break;
    case 3:
        self->stepIndex = -1;
        self->waitFlags = 0;
        if (self->mode == 2) {
            PushStackValue(&g_camera->targetController, 4);
            PushCameraController(g_camera, 6, &g_camera->targetController, 0, 0);
            AcquirePadSelectFlag(g_currentWorld);
            SetBinocucomSubject(&g_binocucomScreen, 0);
            if (self->dimsVolume != 0) {
                f32 factor = 0.6f;
                SetVolumeChannelFactor(9, 0, factor);
                SetVolumeChannelFactor(9, 1, factor);
            }
        } else {
            PushStackValue(&g_camera->targetController, 3);
            if (self->mode == 0) {
                if (self->cameraAnchorId != -1) {
                    g_camera->targetController.anchorObject = FindFirstObjectByIdMode4(self->world, self->cameraAnchorId, 0);
                } else {
                    g_camera->targetController.anchorObject = 0;
                }
            }
        }
        self->state = next;
        break;
    case 4:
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
