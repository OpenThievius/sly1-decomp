// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the Binocucom screen keeps its state at 0x570 (US 0x260) and its text is wide, so the first
// character is a halfword (US a byte); the copied text caption's announcement flag is at 0x974
// (US 0x464).
// Per-frame update of an exit, as US's UpdateObjectSubGroup.
void UpdateObjectSubGroup(ObjectSubGroup* self, f32 dt)
{
    Vec4 local;
    Vec4 radius;
    UpdatePlacedObject(self, dt);
    switch (self->state) {
    case OBJECT_SUB_GROUP_STATE_LEAVING:
        if (0.0f < self->fadeTime && self->fadeTime < g_gameClock.time) {
            StartObjectSubGroupFade(self);
            self->fadeTime = 0.0f;
        }
        return;
    // Announcing: the caption shows (while the map screen is closed) unless the pause menu, the
    // Binocucom or a conversation's text box is up; then on as the other states.
    case OBJECT_SUB_GROUP_STATE_ANNOUNCING:
        if (g_mapScreenListOpen == 0) {
            if (g_pauseMenuOpen != 0 || ((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_LOOK || ((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_CONVERSATION
                || (((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_FRAMED_CAPTION && ((PalBinocucomScreen*)&g_binocucomScreen)->text[0] != 0)) {
                g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
            } else {
                SetScreenElementHoldTime(&g_copiedTextCaption, 0.0f);
                SetElementTextFromPackedEntry(&g_copiedTextCaption, GetLevelIdByKey(self->levelEntry));
                ((PalCopiedTextCaption*)&g_copiedTextCaption)->announce = 0;
                g_copiedTextCaption.vt->show(&g_copiedTextCaption);
            }
        }
    case OBJECT_SUB_GROUP_STATE_STARTED_INSIDE:
    case OBJECT_SUB_GROUP_STATE_STEPPED_OUT:
    case OBJECT_SUB_GROUP_STATE_ARMED:
        break;
    default:
        return;
    }
    // Where the player is, in the exit's frame: inside the zone, or near it.
    Collider* player = (Collider*)GetActiveSwitchedCollider();
    if (player == 0) {
        return;
    }
    TransformPointBetweenFrames(0, self, &player->worldPos, &local);
    s32 inside = IsPointInsideFaceTree((FaceTreeNode*)self->faceTree, (FacePoint*)&local);
    s32 near = 0;
    if (inside == 0 && self->nearCheck != 0 && __builtin_fabsf(local.z) < EXIT_NEAR_HEIGHT) {
        if (Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(local), Vu0::Q(local)))) <= EXIT_NEAR_DISTANCE) {
            near = 1;
        }
    }
    switch (self->state) {
    // Armed: entering leaves; coming near with the exit in view (while the copied-text caption is
    // hidden) announces.
    case OBJECT_SUB_GROUP_STATE_ARMED:
        if (inside != 0) {
            StartObjectSubGroupFinish(self);
        } else if (near != 0) {
            if (g_copiedTextCaptionMode == SCREEN_ELEMENT_MODE_HIDDEN) {
                Camera* camera = g_camera;
                u128 fromCamera = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(camera->position));
                u128 ones = Vu0::Ones();
                Vu0::Q(radius) = Vu0::FromFloat(EXIT_VIEW_RADIUS);
                if ((Vu0::PlaneSigns(Vu0::Q(camera->planes[0]), Vu0::Q(camera->planes[1]), Vu0::Q(camera->planes[2]), fromCamera, ones, Vu0::Q(radius)) ^ CAMERA_ALL_PLANES_INSIDE) == 0) {
                    SetObjectSubGroupState(self, OBJECT_SUB_GROUP_STATE_ANNOUNCING);
                }
            }
        }
        break;
    // Announcing: entering leaves; going away arms it again.
    case OBJECT_SUB_GROUP_STATE_ANNOUNCING:
        if (inside != 0) {
            StartObjectSubGroupFinish(self);
        } else if (near == 0) {
            SetObjectSubGroupState(self, OBJECT_SUB_GROUP_STATE_ARMED);
        }
        break;
    // Just stepped out: stepping back in starts over; after a while outside it arms.
    case OBJECT_SUB_GROUP_STATE_STEPPED_OUT:
        if (inside != 0) {
            SetObjectSubGroupState(self, OBJECT_SUB_GROUP_STATE_STARTED_INSIDE);
        } else if (self->nearWaitTime < g_gameClock.time - self->stateStartTime) {
            SetObjectSubGroupState(self, OBJECT_SUB_GROUP_STATE_ARMED);
        }
        break;
    // Started inside (the player arrived in the zone): wait until he steps out.
    case OBJECT_SUB_GROUP_STATE_STARTED_INSIDE:
        if (inside == 0) {
            SetObjectSubGroupState(self, OBJECT_SUB_GROUP_STATE_STEPPED_OUT);
        }
        break;
    }
}
