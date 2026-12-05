// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the Binocucom screen keeps its state at 0x570 (US 0x260) and its text is wide, so the first
// character is a halfword (US a byte); the copied text caption's announcement flag is at 0x974
// (US 0x464).
void UpdateObjectSubGroup(ObjectSubGroup* self, f32 dt)
{
    Vec4 local;
    Vec4 radius;
    UpdatePlacedObject(self, dt);
    switch (self->state) {
    // 5, leaving: start the fade when its time comes.
    case 5: {
        f32 t = self->fadeTime;
        f32 zero = 0.0f;
        if (zero < t) {
            if (t < g_gameClock.time) {
                StartObjectSubGroupFade(self);
                self->fadeTime = zero;
            }
        }
        return;
    }
    // 4, announcing: show the destination's caption unless a text box is in the way.
    case 4:
        if (D_0026FA64 == 0) {
            if (D_002701C4 != 0 || ((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_LOOK || ((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_CONVERSATION
                || (((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_FRAMED_CAPTION && ((PalBinocucomScreen*)&g_binocucomScreen)->text[0] != 0)) {
                g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
            } else {
                SetScreenElementHoldTime(&g_copiedTextCaption, 0.0f);
                SetElementTextFromPackedEntry(&g_copiedTextCaption, GetLevelIdByKey(self->levelEntry));
                ((PalCopiedTextCaption*)&g_copiedTextCaption)->announce = 0;
                g_copiedTextCaption.vt->show(&g_copiedTextCaption);
            }
        }
    case 0:
    case 1:
    case 3:
        break;
    default:
        return;
    }
    // Where the player is: inside the zone, or near it (within 1000 across and 300 up or down).
    Collider* player = (Collider*)GetActiveSwitchedCollider();
    if (player == 0) {
        return;
    }
    TransformPointBetweenFrames(0, self, &player->worldPos, &local);
    s32 inside = IsPointInsideFaceTree((FaceTreeNode*)self->faceTree, (FacePoint*)&local);
    s32 near = 0;
    if (inside == 0 && self->nearCheck != 0 && __builtin_fabsf(local.z) < 300.0f) {
        if (Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(local), Vu0::Q(local)))) <= 1000.0f) {
            near = 1;
        }
    }
    switch (self->state) {
    // 3, armed: entering leaves; coming near in view announces.
    case 3:
        if (inside != 0) {
            StartObjectSubGroupFinish(self);
        } else if (near != 0) {
            if (D_0026F388 == 0) {
                Camera* c = g_camera;
                u128 d = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(c->position));
                u128 ones = Vu0::Ones();
                Vu0::Q(radius) = Vu0::FromFloat(100.0f);
                if ((Vu0::PlaneSigns(Vu0::Q(c->planes[0]), Vu0::Q(c->planes[1]), Vu0::Q(c->planes[2]), d, ones, Vu0::Q(radius)) ^ 0xF0) == 0) {
                    SetObjectSubGroupState(self, 4);
                }
            }
        }
        break;
    case 4:
        if (inside != 0) {
            StartObjectSubGroupFinish(self);
        } else if (near == 0) {
            SetObjectSubGroupState(self, 3);
        }
        break;
    // 1, just stepped out: stepping back in returns to 0; after a while outside it arms.
    case 1:
        if (inside != 0) {
            SetObjectSubGroupState(self, 0);
        } else if (self->nearWaitTime < g_gameClock.time - self->stateStartTime) {
            SetObjectSubGroupState(self, 3);
        }
        break;
    // 0, the player starts inside: wait until he steps out.
    case 0:
        if (inside == 0) {
            SetObjectSubGroupState(self, 1);
        }
        break;
    }
}
