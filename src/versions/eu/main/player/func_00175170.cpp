// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the Binocucom screen's sequence sits at 0x5B0 (not 0x324).
// The player's words by offset, as player.cpp wrote them before its fields were named.
#define PS(T, o) (*(T*)((u8*)self + (o)))

void SetPlayerState(Player* self, s32 state, s32 sub)
{
    void* walker;
    s32 sound = -1;
    f32 start = 0.0f;
    void* anim = 0;
    f32 speed = 1.0f;
    s32 flag = 1;
    s32 layers = 0;
    s32 walkerId = -1;
    s32 skip = 0;
    walker = 0;

    if (self->state == state && self->subState == sub) {
        return;
    }
    self->pendingFlags &= ~1;
    // Leaving the old state: undo what it set up.
    if (self->state != state) {
        switch (self->state) {
        // Landing: the landing sound, the landing listener of what he lands on, and the cane
        // put away unless he catches a hook or a path.
        case PLAYER_STATE_AIR: {
            self->penalizedTarget = 0;
            if (state != PLAYER_STATE_SWING && state != PLAYER_STATE_CLIMB) {
                StartSoundEffect(0x49, 0, self, 0, 1000.0f, 500.0f, 0.7f, 0.0f, 0.0f, 0, 0);
            }
            self->jumpKind = -1;
            if (self->caneMode == PLAYER_CANE_MODE_REACH && state != PLAYER_STATE_CLIMB && state != PLAYER_STATE_SWING) {
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            }
            if (self->containingCollider == 0) {
                void* listener = 0;
                switch (state) {
                case PLAYER_STATE_CONTEXT:
                    switch (self->contextMode) {
                    case PLAYER_CONTEXT_MODE_RAIL:
                    case PLAYER_CONTEXT_MODE_SPIRE:
                        listener = PS(void*, 0x2720);
                        break;
                    case PLAYER_CONTEXT_MODE_SNEAK:
                    case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                    case PLAYER_CONTEXT_MODE_INVISIBLE:
                    case PLAYER_CONTEXT_MODE_REACH:
                    case PLAYER_CONTEXT_MODE_VAULT:
                        listener = PS(void*, 0x271C);
                        break;
                    }
                    break;
                case PLAYER_STATE_STAND:
                case PLAYER_STATE_RUN:
                case PLAYER_STATE_WALK_EIGHT_WAY:
                case PLAYER_STATE_KEY_SCENE:
                case PLAYER_STATE_DIVE:
                case PLAYER_STATE_BINOCUCOM:
                    listener = PS(void*, 0x271C);
                    break;
                }
                if (listener != 0) {
                    SendEmptyMessage((MemberObject*)listener);
                }
            }
            if (!(GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW)) {
                self->slowDownHeld = 0;
            }
            break;
        }
        case PLAYER_STATE_WALK_EIGHT_WAY:
            self->eightWayHalf = -1;
            break;
        case PLAYER_STATE_SWING: {
            if (state == PLAYER_STATE_AIR) {
                self->penalizedTarget = self->boundObject;
            }
            TriggerScriptEvent(self->boundObject, 3, 0, 0);
            BaseObject* object = self->boundObject;
            object->desc->removeListener(object, self);
            self->previousBoundObject = self->boundObject;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            PS(Attachment*, 0x251C)->positionMode = -1;
            PS(Attachment*, 0x251C)->rotationMode = -1;
            PlacedObject* part = (PlacedObject*)self->armPartB;
            part->desc02()->chooseActiveAttachments(part);
            PS(Attachment*, 0x2520)->rotationMode = -1;
            part = (PlacedObject*)self->cane;
            part->desc02()->chooseActiveAttachments(part);
            SetTurningColliderLinkFlag(self, 1);
            if (self->linkSystem != 0) {
                RemoveColliderAttachment(((ColliderAttachment*)self->linkSystem)->target, (ColliderAttachment*)self->linkSystem);
                ReleaseAttachRecords((World*)self->world, (ColliderAttachment*)self->linkSystem);
                self->linkSystem = 0;
            }
            ResetTrailRing(&self->trail);
            break;
        }
        case PLAYER_STATE_CLIMB: {
            if (state == PLAYER_STATE_AIR) {
                self->penalizedTarget = self->aimCurve;
            }
            TriggerScriptEvent(self->aimCurve, 3, 0, 0);
            BaseObject* object = self->aimCurve;
            object->desc->removeListener(object, self);
            SetFlaggedLinkContactMask(self, self->aimCurve, 0);
            self->previousAimCurve = self->aimCurve;
            PS(f32, 0x2218) = PS(f32, 0x220C);
            s32 aim = PLAYER_CANE_MODE_NONE;
            if (state == PLAYER_STATE_AIR && self->climbReleaseAnim != 0) {
                aim = PLAYER_CANE_MODE_CLIMB_RELEASE;
            }
            SetPlayerCaneMode(self, aim);
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(self->pos));
            self->poseOffset.z = 0.0f;
            ResetTrailRing(&self->trail);
            break;
        }
        case PLAYER_STATE_LEDGE_HANG:
            SetFlaggedLinkContactMask(self, (BaseObject*)self->ledgeCollider, 0);
            self->ledgeCollider = 0;
            break;
        case PLAYER_STATE_HURT:
            PS(s32, 0x23DC) = -1;
            if (self->tailChain != 0) {
                self->tailChain->gravity = g_zeroVector;
            }
            if (self->secondChain != 0) {
                self->secondChain->gravity = g_zeroVector;
            }
            self->data.pickupReachActive = 1;
            ResetTrailRing(&self->trail);
            self->pulseFadeStart = g_gameClock.time;
            break;
        case PLAYER_STATE_CONTEXT: {
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                StopPlayerAnimation(self);
                StartSoundEffect(0x4E, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                SetPartHeldByPlayer(self->heldObject, 0);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                TriggerScriptEvent(self->targetNode, 3, 0, 0);
                self->targetNode->desc->removeListener(self->targetNode, self);
                SetFlaggedLinkContactMask(self, self->targetNode, 0);
                self->heldObject = 0;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                TriggerScriptEvent(self->targetTrack, 3, 0, 0);
                self->targetTrack->desc->removeListener(self->targetTrack, self);
                SetFlaggedLinkContactMask(self, self->targetTrack, 0);
                self->heldObject = 0;
                break;
            case PLAYER_CONTEXT_MODE_REACH:
                if (self->caneMode == PLAYER_CANE_MODE_REACH && state != PLAYER_STATE_CLIMB && state != PLAYER_STATE_SWING) {
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                }
                break;
            case PLAYER_CONTEXT_MODE_VAULT: {
                PlacedObject* object = self->targetSwitch;
                self->heading = WrapAngle(ArctangentOfRatio(object->worldRot.r[0].y, object->worldRot.r[0].x) + 1.0f);
                self->targetSwitch = 0;
                break;
            }
            case PLAYER_CONTEXT_MODE_INVISIBLE:
            default:
                self->heldObject = 0;
                break;
            }
            if (state == PLAYER_STATE_AIR) {
                if (self->targetCurve != 0) {
                    self->penalizedTarget = self->targetCurve;
                } else if (self->targetPoint != 0) {
                    self->penalizedTarget = self->targetPoint;
                } else if (self->targetNode != 0) {
                    self->penalizedTarget = self->targetNode;
                } else if (self->targetTrack != 0) {
                    self->penalizedTarget = self->targetTrack;
                } else {
                    self->penalizedTarget = 0;
                }
            }
            self->eightWayHalf = -1;
            self->contextMode = PLAYER_CONTEXT_MODE_NONE;
            self->targetCurve = 0;
            self->targetPoint = 0;
            self->targetNode = 0;
            self->targetTrack = 0;
            if (self->forcedOnOffObject != 0) {
                SetOnOffObjectForcedState(self->forcedOnOffObject, 0);
                self->forcedOnOffObject = 0;
            }
            self->cameraSpringMode = 0;
            if (PS(void*, 0x26A4) != 0) {
                ReleaseSoundLevel((SoundLevelEntry*)(PS(void*, 0x26A4)));
                PS(void*, 0x26A4) = 0;
            }
            BaseObject* object = PS(BaseObject*, 0x272C);
            if (object != 0) {
                object->desc->removeFromParent(object);
            }
            break;
        }
        case PLAYER_STATE_SCRIPTED:
            SetColliderAnchors(self, 0, 0, 3, 0);
            SetColliderTreeContactsDropped(self, 0);
            break;
        case PLAYER_STATE_DIVE: {
            BaseObject* object = self->attackVolumes[ATTACK_VOLUME_DIVE];
            self->aimTarget = 0;
            self->boundObject = 0;
            if (object != 0) {
                object->desc->removeFromParent(object);
            }
            break;
        }
        case PLAYER_STATE_BINOCUCOM:
            RemoveCameraControllers(g_camera, 0xF, 6, (CameraController*)((u8*)g_camera + 0x460), self, 0);
            if (D_00270454 != 0) {
                PopStackElement(&g_elementStack);
            }
            break;
        case PLAYER_STATE_KEY_SCENE:
            self->walkerHost = 0;
            self->desc05()->setMode(self, 0);
            break;
        case PLAYER_STATE_STAND:
            switch (self->caneMode) {
            case PLAYER_CANE_MODE_ATTACK_A_STANDING:
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_ATTACK_A);
                break;
            case PLAYER_CANE_MODE_ATTACK_B_STANDING:
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_ATTACK_B);
                break;
            case PLAYER_CANE_MODE_RECOIL_A:
            case PLAYER_CANE_MODE_RECOIL_B:
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                break;
            }
            break;
        case PLAYER_STATE_RUN:
            break;
        case PLAYER_STATE_ROLL:
            self->colliderFlags &= ~((u64)1 << 40);
            self->hook = self->savedHook;
            if (self->stateNodes[13] != 0) {
                SetTurningColliderFollowedMesh(self, (Collider*)self->stateNodes[13], 1);
            }
            break;
        }

        // Entering the new state: its state graph entry, part layers and set-up.
        switch (state) {
        case PLAYER_STATE_STAND:
            walkerId = PLAYER_WALKER_ENTRY_STAND;
            self->edgeEntered = 0;
            walker = self->stateGraph;
            if (self->state == PLAYER_STATE_AIR) {
                s32 late = self->landHard;
                if (late == -1) {
                    f32 limit = 0.95f;
                    if (self->subState == PLAYER_SUBSTATE_DOUBLE_JUMP) {
                        limit = 1.25f;
                    }
                    late = limit < g_gameClock.time - self->stateStartTime;
                }
                if (late == 1 && FindStateEntryIndex((StateGraph*)walker, PLAYER_WALKER_ENTRY_LAND_HARD)) {
                    walkerId = PLAYER_WALKER_ENTRY_LAND_HARD;
                } else if (FindStateEntryIndex((StateGraph*)walker, PLAYER_WALKER_ENTRY_LAND)) {
                    walkerId = PLAYER_WALKER_ENTRY_LAND;
                }
            }
            layers = 3;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        case PLAYER_STATE_RUN:
            anim = (void*)self->sixWayBlend;
            break;
        case PLAYER_STATE_WALK_EIGHT_WAY:
            anim = (void*)self->eightWayBlend;
            break;
        case PLAYER_STATE_AIR:
            if (self->jumpKind == -1) {
                self->jumpKind = 0;
            }
            self->landHard = -1;
            self->canDoubleJump = 0;
            PS(f32, 0x249C) = 3.40282347e+38f;
            break;
        case PLAYER_STATE_SWING: {
            self->linkReturnState = -1;
            self->linkTowardRamp = self->linkMoveRamp = 1.0f;
            anim = self->linkBlend;
            self->linkPushTime = g_gameClock.time;
            start = 0.5f;
            SetTurningColliderLinkFlag(self, 0);
            speed = 0.0f;
            PS(Attachment*, 0x251C)->positionMode = 2;
            PS(Attachment*, 0x251C)->rotationMode = 2;
            PlacedObject* part = (PlacedObject*)self->armPartB;
            part->desc02()->chooseActiveAttachments(part);
            PS(Attachment*, 0x2520)->rotationMode = 2;
            part = (PlacedObject*)self->cane;
            part->desc02()->chooseActiveAttachments(part);
            Vec4 pos;
            Mat3 rotA;
            Mat3 rotB;
            f32 heading;
            ComputePlayerLinkPose(self, &pos, &rotA, &rotB);
            Vu0::Q(PS(Vec4, 0x22F0)) = Vu0::Sub(Vu0::Q(((PlacedObject*)self->armPartB)->pos), Vu0::Q(pos));
            MultiplyMatrices3x3(&rotA, &((PlacedObject*)self->armPartB)->rot, &PS(Mat3, 0x2300));
            MultiplyMatrices3x3(&rotB, &((PlacedObject*)self->cane)->rot, &PS(Mat3, 0x2330));
            TriggerScriptEvent(self->boundObject, 2, 0, 0);
            BaseObject* object = self->boundObject;
            object->desc->addListener(object, self);
            GetLinkedObjectHeading(self, &heading);
            f32 back = WrapAngle(heading + 3.14159274f);
            s32 kind = 1;
            if (self->boundObject != 0) {
                kind = self->boundObject->swingFacing;
            }
            switch (kind) {
            case 2:
                self->heading = back;
                self->linkReversed = 1;
                break;
            case 1:
                self->heading = heading;
                self->linkReversed = 0;
                break;
            case 0:
                if (__builtin_fabsf(WrapAngle(heading - self->stickHeading)) < 1.57079637f) {
                    self->heading = heading;
                    self->linkReversed = 0;
                } else {
                    self->heading = back;
                    self->linkReversed = 1;
                }
                break;
            }
            u128 zero = Vu0::Zero();
            sound = self->boundObject->grabSound;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_HOOK);
            for (Collider* collider = (Collider*)self->boundObject->parent; collider != 0; collider = (Collider*)collider->parent) {
                if (collider->desc->flags & 2) {
                    if ((collider->linearAnchorMode != 3 && collider->positionAttachment != 0 && collider->positionAttachment->positionMode == 1) ||
                        (collider->angularAnchorMode != 3 && collider->orientationAttachment != 0 && collider->orientationAttachment->rotationMode == 1)) {
                        ColliderAttachment* attachment = TakeAttachRecord((World*)self->world);
                        attachment->owner = self;
                        attachment->target = collider;
                        AddColliderAttachment(collider, attachment);
                        self->linkSystem = attachment;
                        break;
                    }
                }
            }
            Vu0::Q(self->headingVelocity) = zero;
            PlacePlayerOnLinkedObject(self);
            break;
        }
        case PLAYER_STATE_CLIMB: {
            TriggerScriptEvent(self->aimCurve, 2, 0, 0);
            BaseObject* object = self->aimCurve;
            object->desc->addListener(object, self);
            SetFlaggedLinkContactMask(self, self->aimCurve, 1);
            self->pathStickSide = -1;
            TargetVector* track = self->aimCurve;
            PathCurve* curve = track->curve;
            s32 turn = track->climbFlip;
            Vec4 pathPoint;
            Vec4 refPoint;
            switch (turn) {
            case 0:
                self->pathFlipped = 0;
                break;
            case 1:
                self->pathFlipped = 1;
                break;
            default: {
                if (curve->vt->sampleAtLength != 0) {
                    curve->vt->sampleAtLength(curve, self->pathPos + g_pathProbeDistance, &pathPoint, 0);
                    if (curve->vt->sampleAtLength != 0) {
                        curve->vt->sampleAtLength(curve, self->pathPos - g_pathProbeDistance, &refPoint, 0);
                    }
                }
                TransformPointBetweenFrames((PlacedObject*)self->aimCurve->parent, 0, &pathPoint, &pathPoint);
                TransformPointBetweenFrames((PlacedObject*)self->aimCurve->parent, 0, &refPoint, &refPoint);
                Vec4 dir;
                *(u128*)&dir = NormalizeOrFallback(Vu0::Sub(Vu0::Vec::Of(pathPoint), Vu0::Vec::Of(refPoint)), Vu0::Vec::Of(g_unitZVector)).q;
                self->pathFlipped = dir.z < -g_steepSlopeThreshold;
                break;
            }
            }
            f32 len = PS(f32, 0x220C);
            self->pathPos = len;
            if (curve->wrap == 0) {
                if (self->pathFlipped != 0) {
                    self->pathPos = ClampPathPosition(len, curve->lengths[0] + g_pathFinishMargin, curve->lengths[curve->count - 1] - g_pathStartMargin);
                } else {
                    self->pathPos = ClampPathPosition(len, curve->lengths[0] + g_pathStartMargin, curve->lengths[curve->count - 1] - g_pathFinishMargin);
                }
            }
            if (curve->vt->sampleAtLength != 0) {
                curve->vt->sampleAtLength(curve, self->pathPos, &pathPoint, 0);
            }
            TransformPointBetweenFrames((PlacedObject*)self->aimCurve->parent, 0, &pathPoint, &pathPoint);
            TransformPointBetweenFrames(self, 0, &self->climbHandPoint, &refPoint);
            Vu0::Q(self->pathPoseOffset) = Vu0::Sub(Vu0::Q(pathPoint), Vu0::Q(refPoint));
            sound = self->aimCurve->grabSound;
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(pathPoint));
            break;
        }
        // Onto a ledge: the grab clip and the slack between his hands and the ledge point.
        case PLAYER_STATE_LEDGE_HANG: {
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            sound = 0x59;
            SetFlaggedLinkContactMask(self, (BaseObject*)self->ledgeCollider, 1);
            Vec4 pos;
            Mat3 frame;
            Vec4 minusOne;
            TransformPointBetweenFrames((PlacedObject*)self->ledgeCollider, 0, (Vec4*)self->ledgeLocalPoint, &pos);
            Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
            Vu0::Q(frame.r[0]) = Vu0::MulX(Vu0::Q(self->ledgeOffset), Vu0::Q(minusOne));
            BuildPerpendicularPair(&frame.r[0], &frame.r[1], &g_unitZVector, &g_unitZVector);
            Vu0::Q(pos) = Vu0::Sub(Vu0::Q(pos), Vu0::Rotate(frame, Vu0::Q(self->ledgeHandOffset)));
            anim = PS(void*, 0x1038);
            Vu0::Q(self->ledgeSlack) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(pos));
            self->pathPoseOffset = g_zeroVector;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        }
        case PLAYER_STATE_HURT:
            if (self->tailChain != 0) {
                self->tailChain->gravity = *(Vec4*)g_hurtChainGravity;
            }
            if (self->secondChain != 0) {
                self->secondChain->gravity = *(Vec4*)g_hurtChainGravity;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            self->data.pickupReachActive = 0;
            self->pulseFadeStart = 3.40282347e+38f;
            break;
        case PLAYER_STATE_CONTEXT: {
            s32 loud = 0;
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                StopPlayerAnimation(self);
                StartSoundEffect(0x4D, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                loud = 1;
                SetPartHeldByPlayer(self->heldObject, 1);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                TriggerScriptEvent(self->targetNode, 2, 0, 0);
                self->targetNode->desc->addListener(self->targetNode, self);
                SetFlaggedLinkContactMask(self, self->targetNode, 1);
                layers = 1;
                break;
            case PLAYER_CONTEXT_MODE_RAIL: {
                Rail* track = self->targetTrack;
                layers = 1;
                TriggerScriptEvent(track, 2, 0, 0);
                track->desc->addListener(track, self);
                SetFlaggedLinkContactMask(self, track, 1);
                self->pathStickSide = -1;
                Vec4 dir;
                Vec4 tan;
                PathCurve* curve = track->curve;
                if (curve->vt->sampleAtTime != 0) {
                    curve->vt->sampleAtTime(curve, self->trackPos, 0, &tan);
                }
                TransformDirectionBetweenFrames((PlacedObject*)track->parent, 0, &tan, &dir);
                dir.z = 0.0f;
                AsStoredVec(dir) = NormalizeOrFallback(Vu0::Vec::Of(dir), Vu0::Vec::Of(g_unitXVector));
                s32 back = 1;
                if (!(Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(dir), Vu0::Q(self->worldRot.r[0]))) < g_railReverseFacingDot)) {
                    back = 0;
                }
                self->trackReversed = back;
                break;
            }
            case PLAYER_CONTEXT_MODE_VAULT:
                self->desc02()->setVelocity(self, (Vec4*)&g_zeroVector);
                loud = 1;
                self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
                Vu0::Q(self->headingVelocity) = Vu0::Zero();
                ActivateSwitchedCollider(self->targetSwitch);
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE: {
                BaseObject* object = PS(BaseObject*, 0x272C);
                if (object != 0) {
                    object->desc->addToParent(object);
                    loud = 1;
                }
                if (HasNoAlertedGuardSquad(self)) {
                    StartSoundEffect(0x94, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
                } else {
                    StartSoundEffect(0x7E, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
                }
                break;
            }
            case PLAYER_CONTEXT_MODE_SNEAK:
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                loud = 1;
                if (self->state != PLAYER_STATE_AIR || (self->subState != PLAYER_SUBSTATE_LEAP_TO_CURVE && self->subState != PLAYER_SUBSTATE_LEAP_TO_POINT)) {
                    StartSoundEffect(0x94, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
                }
                break;
            }
            self->onOffPhase = -1;
            if (loud) {
                PS(void*, 0x26A4) = PushSoundLevel(-20);
            }
            break;
        }
        case PLAYER_STATE_KEY_SCENE: {
            Vec4 toFocus;
            if (self->walkerHost != 0) {
                Vu0::Q(toFocus) = Vu0::Sub(Vu0::Q(((PlacedObject*)self->walkerHost)->worldPos), Vu0::Q(g_player->worldPos));
            } else {
                Vu0::Q(toFocus) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(g_player->worldPos));
            }
            self->heading = ArctangentOfRatio(toFocus.y, toFocus.x);
            TurnColliderTowardHeading(self);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            break;
        }
        case PLAYER_STATE_SCRIPTED:
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            SetColliderAnchors(self, 3, 0, 3, 0);
            SetColliderTreeContactsDropped(self, 1);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->groundContact = 0;
            break;
        case PLAYER_STATE_DIVE:
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            self->foundNodeCount = 0;
            AimPlayerDiveAhead(self);
            break;
        case PLAYER_STATE_BINOCUCOM:
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        case PLAYER_STATE_ROLL:
            self->savedHook = self->hook;
            self->hook = 0;
            self->colliderFlags |= (u64)1 << 40;
            self->sphereRadius = g_rollRadius;
            if (self->stateNodes[13] != 0) {
                SetTurningColliderFollowedMesh(self, 0, 0);
            }
            self->headingVelocity = g_zeroVector;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            break;
        case PLAYER_STATE_MINE:
            self->headingVelocity = g_zeroVector;
            break;
        case PLAYER_STATE_DECOY: {
            BaseObject* object = self->decoy;
            if (IsObjectAttached(object)) {
                TakeCountedColliderTouch(self->decoy, self, 1);
            }
            object = self->decoy;
            object->desc->addToParent(object);
            object = self->decoy;
            object->desc->reparent(object, self);
            object = self->decoy;
            object->desc->removeFromParent(object);
            anim = self->decoyAnim;
            self->headingVelocity = g_zeroVector;
            break;
        }
        case PLAYER_STATE_STUN:
            anim = self->stunAnim;
            self->headingVelocity = g_zeroVector;
            break;
        }
        ReleaseFarPlayerLinks(self);
    }

    // Leaving the old sub-state.
    if (self->subState != sub) {
        switch (self->subState) {
        case PLAYER_SUBSTATE_CONTEXT_SNEAK:
            self->eightWayHalf = -1;
            break;
        case PLAYER_SUBSTATE_BARREL_EXIT: {
            Collider* held = self->heldObject;
            self->heldObject = 0;
            InitContactPairFlags(held->world, held);
            break;
        }
        case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_BARREL) {
                Collider* held = self->heldObject;
                self->heldObject = 0;
                InitContactPairFlags(held->world, held);
            }
            ((Attachment*)self->selfPoseSource)->positionMode = -1;
            self->desc02()->chooseActiveAttachments(self);
            self->headingVelocity = g_zeroVector;
            break;
        case 9:
            if (self->leapTarget != 0) {
                Collider* collider = (Collider*)self->leapTarget->target;
                if (collider != 0) {
                    collider->partMode = 0;
                }
                self->leapTarget = 0;
            }
            ((Attachment*)self->selfPoseSource)->positionMode = -1;
            self->desc02()->chooseActiveAttachments(self);
            self->headingVelocity = g_zeroVector;
            break;
        case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_SPIRE) {
                self->targetNode = 0;
            }
            ((Attachment*)self->selfPoseSource)->positionMode = -1;
            self->desc02()->chooseActiveAttachments(self);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_RAIL:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_RAIL) {
                self->targetTrack = 0;
            }
            ((Attachment*)self->selfPoseSource)->positionMode = -1;
            self->desc02()->chooseActiveAttachments(self);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != self->targetPoint->sneakMode) {
                self->targetPoint = 0;
            }
            ((Attachment*)self->selfPoseSource)->positionMode = -1;
            self->desc02()->chooseActiveAttachments(self);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != self->targetCurve->sneakMode) {
                self->targetCurve = 0;
            }
            ((Attachment*)self->selfPoseSource)->positionMode = -1;
            self->desc02()->chooseActiveAttachments(self);
            break;
        case PLAYER_SUBSTATE_JUMP_ATTACK:
        case PLAYER_SUBSTATE_DIVE_COLLECTION: {
            if (self->caneMode == PLAYER_CANE_MODE_NONE) {
                self->aimTarget = 0;
                self->boundObject = 0;
            }
            BaseObject* object = self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
            if (object != 0) {
                object->desc->removeFromParent(object);
            }
            object = self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
            if (object != 0) {
                object->desc->removeFromParent(object);
            }
            break;
        }
        case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
            SetColliderTreeContactsDropped(self, 0);
            FillMemory(&self->touchedObject, 0, 0x20);
        case PLAYER_SUBSTATE_LEAP_TO_HOOK:
        case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
            ((Attachment*)self->selfPoseSource)->positionMode = -1;
            self->desc02()->chooseActiveAttachments(self);
            break;
        case PLAYER_SUBSTATE_CLIMB_GRAB:
            if (state == PLAYER_STATE_CLIMB) {
                SetPlayerCaneMode(self, self->climbGrabAnim != 0 ? PLAYER_CANE_MODE_CLIMB_GRAB : PLAYER_CANE_MODE_CLIMB);
            }
            break;
        case PLAYER_SUBSTATE_BINOCUCOM_LOOK: {
            f32 full = 1.0f;
            SetVolumeChannelFactor(5, 0, full);
            SetVolumeChannelFactor(5, 1, full);
            break;
        }
        case PLAYER_SUBSTATE_WATER_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_DROWN:
            self->tailChain->gravity = g_zeroVector;
            break;
        case PLAYER_SUBSTATE_KEY_COLLECTED:
            if (self->forcedOnOffObject != 0) {
                SetOnOffObjectForcedState(self->forcedOnOffObject, 0);
                self->forcedOnOffObject = 0;
            }
            break;
        case PLAYER_SUBSTATE_ROLL: {
            BaseObject* object = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
            if (object != 0) {
                object->desc->removeFromParent(object);
            }
            break;
        }
        }

        // Entering the new sub-state: mostly the clip (or state graph entry) and sound to play.
        switch (sub) {
        case PLAYER_SUBSTATE_NONE:
            break;
        case PLAYER_SUBSTATE_JUMP: {
            Vec4 velocity;
            self->steerKeepsDirection = 0;
            self->canDoubleJump = 1;
            self->jumpStickPhase = 0;
            f32 now = g_gameClock.time;
            self->stickReleaseTime = now;
            self->stickFullTime = now;
            self->jumpStartTime = now;
            self->jumpSpeed = g_jumpSpeedBase * Fpu::Sqrt(self->gravityScale);
            self->groundContact = 0;
            StartSoundEffect(0x4F, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            ComputePlayerJumpVelocity(self, &velocity);
            switch (self->jumpKind) {
            case 1:
                anim = PS(void*, 0x1028);
                break;
            case 4:
                self->jumpSpeed *= g_jumpKind4SpeedScale;
                anim = PS(void*, 0x1028);
                break;
            case 3:
                self->jumpSpeed *= g_jumpKind3SpeedScale;
                anim = PS(void*, 0x1028);
                break;
            case 0:
            case 2:
                if (self->jumpKind == 2) {
                    anim = PS(void*, 0x1024);
                } else {
                    anim = PS(void*, 0x1020);
                }
                break;
            }
            if (anim == 0) {
                anim = PS(void*, 0x1020);
            }
            if (self->jumpKind == 4 && self->stickLevel == 0.0f) {
                ComputePolarOffset((Vec3*)&velocity, self->heading, 100.0f, velocity.z);
                self->jumpStickPhase = 3;
            } else {
                ComputePolarOffset((Vec3*)&velocity, self->stickHeading, self->jumpSpeed * self->stickLevel, velocity.z);
            }
            self->desc02()->setVelocity(self, &velocity);
            break;
        }
        case PLAYER_SUBSTATE_JUMP_RISE:
            skip = 1;
            break;
        case PLAYER_SUBSTATE_FALL:
            if (self->subState != PLAYER_SUBSTATE_JUMP_RISE && self->subState != PLAYER_SUBSTATE_BARREL_EXIT) {
                switch (self->jumpKind) {
                case 1:
                case 3:
                case 4:
                    anim = PS(void*, 0x1028);
                    break;
                case 0:
                    anim = PS(void*, 0x1020);
                    break;
                case 2:
                    anim = PS(void*, 0x1024);
                    break;
                }
                start = GetAnimationMarkerTime((Animation*)anim, 0x134);
            } else {
                skip = 1;
            }
            break;
        case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
            ((Attachment*)self->selfPoseSource)->positionMode = 4;
            self->desc02()->chooseActiveAttachments(self);
            if (self->state == PLAYER_STATE_AIR) {
                skip = 1;
            } else {
                anim = PS(void*, 0x1020);
            }
            InitContactPairFlags(self->heldObject->world, self->heldObject);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        case 9: {
            ((Attachment*)self->selfPoseSource)->positionMode = 4;
            self->desc02()->chooseActiveAttachments(self);
            if (self->state == PLAYER_STATE_AIR) {
                skip = 1;
            } else {
                anim = PS(void*, 0x1020);
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            Collider* collider = (Collider*)self->leapTarget->target;
            anim = PS(void*, 0x1030);
            if (collider != 0) {
                collider->partMode = 3;
            }
            break;
        }
        case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
        case PLAYER_SUBSTATE_LEAP_TO_RAIL: {
            Vec4 velocity;
            ComputeUpwardBoostVelocity(self, &velocity);
            self->desc02()->setVelocity(self, &velocity);
            ((Attachment*)self->selfPoseSource)->positionMode = 4;
            self->desc02()->chooseActiveAttachments(self);
            anim = PS(void*, 0x1030);
            self->canDoubleJump = 0;
            AsStoredVec(self->headingVelocity) = Vu0::Vec::Zero();
            StartSoundEffect(0x50, 0, 0, 0, 3000.0f, 300.0f, g_soundEffect50Volume, g_soundEffect50Pitch, 0.0f, 0, 0);
            break;
        }
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
        case PLAYER_SUBSTATE_LEAP_TO_HOOK:
        case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
            skip = 1;
            ((Attachment*)self->selfPoseSource)->positionMode = 4;
            self->desc02()->chooseActiveAttachments(self);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->canDoubleJump = 0;
            if (sub == PLAYER_SUBSTATE_LEAP_TO_CURVE || sub == PLAYER_SUBSTATE_LEAP_TO_POINT) {
                StartSoundEffect(0x94, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
            }
            break;
        case PLAYER_SUBSTATE_BARREL_EXIT: {
            Vec4 velocity;
            anim = PS(void*, 0xE2C);
            Vu0::Q(velocity) = Vu0::Add(Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::Scalar(Fpu::Sqrt(self->gravityScale) * 800.0f)), Vu0::Q(self->velocity));
            self->desc02()->setVelocity(self, &velocity);
            self->canDoubleJump = 1;
            break;
        }
        case PLAYER_SUBSTATE_LAUNCHED:
            self->canDoubleJump = 1;
            self->steerKeepsDirection = 1;
            self->jumpStickPhase = 2;
            self->jumpSpeed = g_jumpSpeedBase * Fpu::Sqrt(self->gravityScale);
            self->steerDirection = self->velocity;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->groundContact = 0;
            anim = PS(void*, 0x1020);
            self->steerDirection.z = 0.0f;
            break;
        case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
            self->canDoubleJump = 1;
            self->groundContact = 0;
            if (self->hitCounted != 0) {
                anim = self->subStateAnims[43];
            } else {
                anim = PS(void*, 0x1020);
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            if (self->touchedObject != 0 && IsObjectOfKind((BaseObject*)self->touchedObject, 0x70)) {
                self->heading = ArctangentOfRatio(self->velocity.y, self->velocity.x);
                TurnColliderTowardHeading(self);
            }
            ((Attachment*)self->selfPoseSource)->positionMode = 4;
            self->desc02()->chooseActiveAttachments(self);
            SetColliderTreeContactsDropped(self, 1);
            self->groundContact = 0;
            break;
        case PLAYER_SUBSTATE_JUMP_ATTACK:
            self->foundNodeCount = 0;
            self->steerKeepsDirection = 1;
            sound = 10;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            anim = PS(void*, 0x25C0);
            AimPlayerJumpAttackAhead(self);
            self->caneModeEndTime = g_gameClock.time + g_jumpAttackStrikeDuration;
            break;
        case PLAYER_SUBSTATE_DIVE_COLLECTION:
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->steerKeepsDirection = 1;
            self->foundNodeCount = 0;
            anim = self->markerAnim;
            break;
        case PLAYER_SUBSTATE_DOUBLE_JUMP: {
            Vec4 velocity;
            self->canDoubleJump = 0;
            anim = PS(void*, 0x1034);
            ComputeUpwardBoostVelocityUnitSlope(self, &velocity);
            self->desc02()->setVelocity(self, &velocity);
            break;
        }
        case PLAYER_SUBSTATE_CONTEXT_IDLE:
        case PLAYER_SUBSTATE_CONTEXT_ENTER:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                anim = PS(void*, 0xB24);
                break;
            case PLAYER_CONTEXT_MODE_BARREL:
                anim = PS(void*, 0xE24);
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                anim = PS(void*, 0xC34);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                walker = self->stateGraph;
                walkerId = PLAYER_WALKER_ENTRY_SPIRE_ENTER;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                if (self->targetTrack->slides != 0 && self->pathLeanBlend != 0) {
                    anim = self->pathLeanBlend;
                    self->pathLean = self->pathLeanRate = 0.0f;
                } else {
                    walker = self->stateGraph;
                    walkerId = PLAYER_WALKER_ENTRY_RAIL_ENTER;
                }
                layers = 3;
                break;
            case PLAYER_CONTEXT_MODE_REACH:
                anim = PS(void*, 0x1014);
                break;
            case PLAYER_CONTEXT_MODE_VAULT:
                anim = 0;
                break;
            }
            break;
        case PLAYER_SUBSTATE_CONTEXT_SNEAK:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                speed = 2.0f;
                anim = PS(void*, 0xB20);
                if (self->forcedOnOffObject == 0) {
                    if (self->targetCurve != 0) {
                        TargetCurve* object = self->targetCurve;
                        if (object->sneakUsesOnOffObject == 0) {
                            self->forcedOnOffObject = 0;
                        } else if (object->target != 0) {
                            self->forcedOnOffObject = (OnOffObject*)object->target;
                        } else {
                            self->forcedOnOffObject = self->ownOnOffObject;
                            ResetPlayerOnOffObject(self);
                            OnOffObject* onOff = self->forcedOnOffObject;
                            onOff->desc->reparent(onOff, self->targetCurve->parent);
                            self->forcedOnOffObject->curve = self->targetCurve->curve;
                        }
                    } else if (self->targetPoint != 0) {
                        TargetPoint* object = self->targetPoint;
                        if (object->sneakUsesOnOffObject == 0) {
                            self->forcedOnOffObject = 0;
                        } else if (object->target != 0) {
                            self->forcedOnOffObject = (OnOffObject*)object->target;
                        } else {
                            self->forcedOnOffObject = self->ownOnOffObject;
                            ResetPlayerOnOffObject(self);
                            OnOffObject* onOff = self->forcedOnOffObject;
                            onOff->desc->reparent(onOff, self->targetPoint->parent);
                            self->forcedOnOffObject->orbitsPoint = 1;
                            self->forcedOnOffObject->orbitCentre = *(Vec4*)&self->targetPoint->pos;
                            self->forcedOnOffObject->orbitRadius = self->targetPoint->circleRadius;
                        }
                    }
                    if (self->forcedOnOffObject == self->ownOnOffObject) {
                        const Vec4* zero = &g_zeroVector;
                        OnOffObject* onOff = self->forcedOnOffObject;
                        onOff->desc02()->setPosition(onOff, (Vec4*)zero);
                        onOff = self->forcedOnOffObject;
                        onOff->desc02()->setRotation(onOff, (Mat3*)&g_identityMatrix);
                        onOff = self->forcedOnOffObject;
                        onOff->desc02()->setVelocity(onOff, (Vec4*)zero);
                        onOff = self->forcedOnOffObject;
                        onOff->desc02()->setSpin(onOff, (Vec4*)zero);
                    }
                    if (self->forcedOnOffObject != 0) {
                        self->forcedOnOffObject->switchedCollider = self;
                        SetOnOffObjectForcedState(self->forcedOnOffObject, 1);
                    }
                }
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                speed = 1.75f;
                anim = PS(void*, 0xC30);
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                anim = (void*)self->eightWayBlend;
                break;
            }
            break;
        case PLAYER_SUBSTATE_CONTEXT_MOVE:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                anim = PS(void*, 0xE20);
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                anim = (void*)self->sixWayBlend;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                anim = PS(void*, 0x1010);
                break;
            }
            break;
        case 19:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                anim = PS(void*, 0xB2C);
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                anim = PS(void*, 0xC3C);
                break;
            }
            break;
        case 18:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                anim = PS(void*, 0xB28);
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                anim = PS(void*, 0xC38);
                break;
            }
            break;
        case PLAYER_SUBSTATE_CLIMB_GRAB:
            anim = PS(void*, 0x1060);
            if (anim == 0) {
                anim = PS(void*, 0x1068);
                start = ((Animation*)anim)->length * 0.5f;
                speed = 0.5f;
            }
            self->pathSpeedEased = 0.0f;
            break;
        case PLAYER_SUBSTATE_CLIMB_IDLE:
            anim = self->pathIdleAnim;
            break;
        case PLAYER_SUBSTATE_CLIMB_FORWARD:
            anim = self->pathBlendItem;
            break;
        case PLAYER_SUBSTATE_CLIMB_BACKWARD:
            anim = self->pathBlendItem;
            speed = -1.0f;
            break;
        case PLAYER_SUBSTATE_CLIMB_TURN:
            anim = PS(void*, 0x1068);
            self->pathFlipped = !self->pathFlipped;
            break;
        case PLAYER_SUBSTATE_KEY_COLLECTED:
        case 29:
        case PLAYER_SUBSTATE_KEY_UNLOCK:
            anim = self->subStateAnims[sub];
            if (sub == PLAYER_SUBSTATE_KEY_COLLECTED && self->keyCollectedOnOffObject != 0) {
                self->forcedOnOffObject = self->keyCollectedOnOffObject;
                SetOnOffObjectForcedState(self->keyCollectedOnOffObject, 1);
            }
            if (sub == PLAYER_SUBSTATE_KEY_UNLOCK) {
                self->desc05()->setMode(self, 3);
            }
            PopActiveSequenceElement(self->world);
            break;
        case PLAYER_SUBSTATE_DIVE:
            anim = PS(void*, 0x25B8);
            sound = 14;
            break;
        case 32:
            anim = PS(void*, 0x25BC);
            break;
        case PLAYER_SUBSTATE_BINOCUCOM_RAISE:
            if (self->binocucomRaiseAnim != 0) {
                anim = self->binocucomRaiseAnim;
            }
            PushCameraController(g_camera, 6, (CameraController*)((u8*)g_camera + 0x460), self, 0);
            break;
        case PLAYER_SUBSTATE_BINOCUCOM_LOOK: {
            f32 dim = 0.6f;
            SetVolumeChannelFactor(5, 0, dim);
            SetVolumeChannelFactor(5, 1, dim);
            StartCameraSounds((CameraSoundOwner*)((u8*)g_camera + 0x460));
            RequestCameraSnap(g_camera, 0);
            ((PalBinocucomScreen*)&g_binocucomScreen)->sequence = self->pendingCaption;
            self->pendingCaption = 0;
            PushStackElement(&g_elementStack, &g_binocucomScreen);
            break;
        }
        case PLAYER_SUBSTATE_BINOCUCOM_LOWER:
            if (self->binocucomLowerAnim != 0) {
                anim = self->binocucomLowerAnim;
            }
            RemoveCameraControllers(g_camera, 0xF, 6, (CameraController*)((u8*)g_camera + 0x460), self, 0);
            RequestCameraSnap(g_camera, 0);
            break;
        case PLAYER_SUBSTATE_WATER_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_KNOCKED:
        case PLAYER_SUBSTATE_DEATH_COLLAPSE:
        case PLAYER_SUBSTATE_DEATH_DROWN:
            if (sub == PLAYER_SUBSTATE_DEATH_KNOCKED) {
                u128 vel = Vu0::Q(self->velocity);
                if (-250.0f < Vu0::ToFloatMoved(Vu0::Dot(vel, Vu0::Q(self->headingMatrix.r[0])))) {
                    sub = 46;
                } else {
                    f32 len = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(vel, vel)));
                    f32 turnBlend = g_knockedTurnCurve[0] + len * (g_knockedTurnCurve[1] + len * g_knockedTurnCurve[2]);
                    f32* range = (f32*)&g_unitRange;
                    f32 lo = range[0];
                    f32 hi = range[1];
                    f32 clamped;
                    if (turnBlend < lo) {
                        clamped = lo;
                    } else if (hi < turnBlend) {
                        clamped = hi;
                    } else {
                        clamped = turnBlend;
                    }
                    self->heading = WrapAngle(self->heading + WrapAngle(ArctangentOfRatio(self->velocity.y, self->velocity.x) + 3.14159274f - self->heading) * clamped);
                    TurnColliderTowardHeading(self);
                }
            }
            anim = self->subStateAnims[sub];
            if (sub == PLAYER_SUBSTATE_DEATH_DROWN || sub == PLAYER_SUBSTATE_WATER_SURVIVE) {
                if (self->tailChain != 0) {
                    self->tailChain->gravity = *(Vec4*)g_waterChainGravity;
                }
            }
            if (sub == PLAYER_SUBSTATE_DEATH_DROWN) {
                Vec4 toFocus;
                Vu0::Q(toFocus) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(self->worldPos));
                self->heading = ArctangentOfRatio(toFocus.y, toFocus.x);
            }
            break;
        case PLAYER_SUBSTATE_PIT_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_PIT: {
            Vec4 toFocus;
            Vu0::Q(toFocus) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(self->worldPos));
            self->heading = ArctangentOfRatio(toFocus.y, toFocus.x);
            anim = self->subStateAnims[sub];
            break;
        }
        case PLAYER_SUBSTATE_HURT_RECOVER:
        case PLAYER_SUBSTATE_KNOCKED_DOWN:
        case PLAYER_SUBSTATE_KNOCKED_BACK:
            anim = self->subStateAnims[sub];
            break;
        case PLAYER_SUBSTATE_SINK_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_SINK:
            self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
            self->heading = self->stickHeading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
            anim = self->subStateAnims[sub];
            break;
        case PLAYER_SUBSTATE_HURT_SHOCKED:
        case PLAYER_SUBSTATE_HURT_BURNED:
            flag = 0;
            self->heading = self->stickHeading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
            anim = self->subStateAnims[sub];
            if (g_freezeShockedAnimation != 0) {
                speed = 0.0f;
            }
            break;
        case PLAYER_SUBSTATE_SWING_PUSH_TOWARD:
        case PLAYER_SUBSTATE_SWING:
        case PLAYER_SUBSTATE_SWING_PUSH_AWAY:
            if (self->stateAnimPlayer != 0 && (void*)self->stateAnimPlayer->key == self->linkBlend) {
                skip = 1;
                break;
            }
            anim = self->linkBlend;
            speed = 0.0f;
            start = ((Animation*)anim)->length * 0.5f;
            break;
        case PLAYER_SUBSTATE_SWING_HANG_STILL:
            walker = self->stateGraph;
            walkerId = PLAYER_WALKER_ENTRY_SWING_HANG_STILL;
            break;
        case PLAYER_SUBSTATE_ROLL: {
            Vec4 velocity;
            u128 vel = Vu0::Q(self->velocity);
            f32 most = g_rollMinStartSpeed;
            Vu0::Q(velocity) = vel;
            s32 slow = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(vel, vel))) < g_rollHeadingStartSpeed[0];
            if (slow) {
                ComputePolarOffset((Vec3*)&velocity, self->heading, most, 0.0f);
            } else {
                f32 len = Vu0::ToFloatMoved(Vu0::Length(vel));
                if (len < most) {
                    Vu0::Q(velocity) = Vu0::MulX(vel, Vu0::Scalar(most / len));
                }
            }
            self->desc02()->setVelocity(self, &velocity);
            velocity.z = 0.0f;
            Vu0::Vec len = NormalizeVecInPlace(velocity, g_zeroVector);
            f32 spinRate = Vu0::ToFloatMoved(len) / self->sphereRadius;
            Vec4 spin;
            Vu0::Q(spin) = Vu0::FromFloats(-spinRate * velocity.y, spinRate * velocity.x, 0.0f);
            self->desc02()->setSpin(self, &spin);
            anim = self->rollAnim;
            if (self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL] != 0) {
                if (GetUsableVaultRewards() & VAULT_REWARD_ELECTRIC_ROLL) {
                    BaseObject* object = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
                    object->desc->addToParent(object);
                }
            }
            break;
        }
        case PLAYER_SUBSTATE_ROLL_AIRBORNE:
        case PLAYER_SUBSTATE_ROLL_END:
            anim = self->rollAnim;
            break;
        case PLAYER_SUBSTATE_MINE_DROP:
            anim = self->mineDropAnim;
            break;
        case PLAYER_SUBSTATE_MINE_DETONATE:
            anim = self->mineDetonateAnim;
            break;
        }
    }

    // Store the new state and sub-state, choose the animation node and parts, then start the
    // clip or the state walker.
    if (state != self->state) {
        self->state = state;
        self->stateStartTime = g_gameClock.time;
    }
    if (sub != self->subState) {
        self->subState = sub;
        self->subStateStartTime = g_gameClock.time;
    }
    SelectPlayerStateAnimation(self);
    SetPlayerPartLayers(self, layers);
    if (sound != -1) {
        StartSoundEffect(sound, 0, 0, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
    if (!skip) {
        StopPlayerAnimation(self);
        if (anim != 0) {
            AnimationArgument args[2];
            AnimationArgument* arg = args;
            if (self->heldObject != 0) {
                arg->id = 0x61;
                arg->value = self->heldObject;
                arg++;
            }
            CreateAnimationPlayer((Animation*)anim, (Animation*)self, arg - args, (TargetBinding*)args, flag, (AnimationPlayer**)&self->stateAnimPlayer, start, speed);
        } else if (walker != 0) {
            self->stateWalker = CreateStateWalker((StateGraph*)walker, self, walkerId, flag);
        }
    }
}
#undef PS
