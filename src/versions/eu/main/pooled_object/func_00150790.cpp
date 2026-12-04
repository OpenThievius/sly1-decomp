// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL: the hint glyph's owner is at 0x570 (US 0x260) and the caption box's child at 0x5B0 (US 0x324).
// The child stored through a packed view, as US's CaptionBoxPacked does.
struct __attribute__((packed)) PalCaptionBoxPacked { u8 pad0[0x5B0]; void* child; };

void SetStepSequenceState(StepSequence* self, s32 next)
{
    s32 cur = self->state2D4;
    if (next == cur) {
        return;
    }
    switch (cur) {
    case 5:
        if (((PalHintGlyphElement*)&g_hintGlyphElement)->owner == self) {
            ((PalHintGlyphElement*)&g_hintGlyphElement)->owner = 0;
        }
        break;
    case 1:
        if (self->mode2D0 != cur) {
            g_controlBlockingElementCount = g_controlBlockingElementCount - 1;
        }
        break;
    case 3:
        *(s32*)self->target304 = 1;
        StopStreamVoice();
        TriggerScriptEvent(self, 0x15, 0, 0);
        if (self->mode2D0 == 2) {
            RemoveCameraControllers(g_camera, 0xF, 6, &g_camera->ctl460, 0, 0);
            ReleasePadSelectFlag(g_currentWorld);
        }
        (void)PopStackValue(&g_camera->ctl460);
        if ((self->waitFlags & 0x10) != 0 && self->player2F8 != 0) {
            StopAnimationPlayer(self->player2F8);
        }
        if (self->mode2D0 == 2 && self->dimsVolume != 0) {
            f32 f = 1.0f;
            SetVolumeChannelFactor(9, 0, f);
            SetVolumeChannelFactor(9, 1, f);
        }
        break;
    case 4:
        ((PalCaptionBoxPacked*)&g_typedTextCaptionBox)->child = 0;
        SetTextPanelState(&g_typedTextCaptionBox, 0);
        break;
    }
    switch (next) {
    case 5:
        if (((PalHintGlyphElement*)&g_hintGlyphElement)->owner != 0) {
            SetStepSequenceState(((PalHintGlyphElement*)&g_hintGlyphElement)->owner, 0);
        }
        ((PalHintGlyphElement*)&g_hintGlyphElement)->owner = self;
        self->state2D4 = next;
        break;
    case 1:
        if (self->mode2D0 != next) {
            g_controlBlockingElementCount = g_controlBlockingElementCount + 1;
        }
        self->state2D4 = next;
        break;
    case 3:
        self->step2E4 = -1;
        self->waitFlags = 0;
        if (self->mode2D0 == 2) {
            PushStackValue(&g_camera->ctl460, 4);
            PushCameraController(g_camera, 6, &g_camera->ctl460, 0, 0);
            AcquirePadSelectFlag(g_currentWorld);
            SetTextPanelSubject(&g_typedTextCaptionBox, 0);
            if (self->dimsVolume != 0) {
                f32 f = 0.6f;
                SetVolumeChannelFactor(9, 0, f);
                SetVolumeChannelFactor(9, 1, f);
            }
        } else {
            PushStackValue(&g_camera->ctl460, 3);
            if (self->mode2D0 == 0) {
                if (self->second300 != -1) {
                    g_camera->ctl460.anchorObject = FindFirstObjectByIdMode4(self->world, self->second300, 0);
                } else {
                    g_camera->ctl460.anchorObject = 0;
                }
            }
        }
        self->state2D4 = next;
        break;
    case 4:
        SetArcTarget(&g_leftArcElement, 0);
        SetArcSpecialObject(&g_leftArcElement, 0);
        SetArcTarget(&g_rightArcElement, 0);
        SetArcSpecialObject(&g_rightArcElement, 0);
        self->state2D4 = next;
        break;
    default:
        self->state2D4 = next;
        break;
    }
    self->time2D8 = g_gameClock.time;
}
