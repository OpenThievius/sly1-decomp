// SPDX-License-Identifier: CC0-1.0
#include "math_constants.h"
#include "pal_screen_element.h"
// PAL: the Binocucom screen's sequence sits at 0x5B0 (not 0x324).

void SetPlayerState(Player* self, s32 state, s32 sub)
{
    void* walkerGraph;
    s32 entrySound = -1;
    f32 animStart = 0.0f;
    void* stateAnim = 0;
    f32 animSpeed = 1.0f;
    s32 animFlags = 1;
    s32 partLayers = 0;
    s32 walkerEntry = -1;
    s32 keepPlaying = 0;
    walkerGraph = 0;

    if (self->state == state && self->subState == sub) {
        return;
    }
    self->pendingFlags &= ~PLAYER_PENDING_STATE;
    // Leaving the old state: undo what it set up.
    if (self->state != state) {
        switch (self->state) {
        // Landing: the landing sound, the landing listener of what he lands on, and the cane
        // put away unless he catches a hook or a path.
        case PLAYER_STATE_AIR: {
            self->penalizedTarget = 0;
            if (state != PLAYER_STATE_SWING && state != PLAYER_STATE_CLIMB) {
                StartSoundEffect(PLAYER_SOUND_LAND, 0, self, 0, 1000.0f, 500.0f, 0.7f, 0.0f, 0.0f, 0, 0);
            }
            self->jumpKind = PLAYER_JUMP_KIND_NONE;
            if (self->caneMode == PLAYER_CANE_MODE_REACH && state != PLAYER_STATE_CLIMB && state != PLAYER_STATE_SWING) {
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            }
            if (self->containingCollider == 0) {
                MemberObject* listener = 0;
                switch (state) {
                case PLAYER_STATE_CONTEXT:
                    switch (self->contextMode) {
                    case PLAYER_CONTEXT_MODE_RAIL:
                    case PLAYER_CONTEXT_MODE_SPIRE:
                        listener = self->perchLandingListener;
                        break;
                    case PLAYER_CONTEXT_MODE_SNEAK:
                    case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                    case PLAYER_CONTEXT_MODE_INVISIBLE:
                    case PLAYER_CONTEXT_MODE_REACH:
                    case PLAYER_CONTEXT_MODE_VAULT:
                        listener = self->landingListener;
                        break;
                    }
                    break;
                case PLAYER_STATE_STAND:
                case PLAYER_STATE_RUN:
                case PLAYER_STATE_WALK_EIGHT_WAY:
                case PLAYER_STATE_KEY_SCENE:
                case PLAYER_STATE_DIVE:
                case PLAYER_STATE_BINOCUCOM:
                    listener = self->landingListener;
                    break;
                }
                if (listener != 0) {
                    SendEmptyMessage(listener);
                }
            }
            if (!(GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW)) {
                self->slowDownHeld = 0;
            }
            break;
        }
        // Out of the eight-way walk: the blend's half is chosen afresh next time.
        case PLAYER_STATE_WALK_EIGHT_WAY:
            self->eightWayHalf = -1;
            break;
        // Off a hook: remember it (so a leap does not pick it again at once), stop listening
        // to it and release the arm and cane poses.
        case PLAYER_STATE_SWING: {
            if (state == PLAYER_STATE_AIR) {
                self->penalizedTarget = self->boundObject;
            }
            StopListeningToGrabbedObject(self, self->boundObject);
            self->previousBoundObject = self->boundObject;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            ReleaseHookPoses(self);
            SetTurningColliderLinkFlag(self, 1);
            if (self->linkSystem != 0) {
                ColliderAttachment* link = (ColliderAttachment*)self->linkSystem;
                RemoveColliderAttachment(link->target, link);
                // Read again: retail reloads it after the call.
                ReleaseAttachRecords(self->world, (ColliderAttachment*)self->linkSystem);
                self->linkSystem = 0;
            }
            ResetTrailRing(&self->trail);
            break;
        }
        // Off a climbing path: remember where, and play the release clip when jumping off.
        case PLAYER_STATE_CLIMB: {
            if (state == PLAYER_STATE_AIR) {
                self->penalizedTarget = self->aimCurve;
            }
            StopListeningToGrabbedObject(self, self->aimCurve);
            SetFlaggedLinkContactMask(self, self->aimCurve, 0);
            self->previousAimCurve = self->aimCurve;
            self->previousAimCurvePos = self->aimCurvePos;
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
        // Off a ledge: stop touching the ledge's collider.
        case PLAYER_STATE_LEDGE_HANG:
            SetFlaggedLinkContactMask(self, (BaseObject*)self->ledgeCollider, 0);
            self->ledgeCollider = 0;
            break;
        // Out of a hurt: the tail chains hang normally again, pickups can be reached, and the pulse fades.
        case PLAYER_STATE_HURT:
            self->f23DC = -1;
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
        // Out of a context move: undo the move's own set-up, then clear the targets.
        case PLAYER_STATE_CONTEXT: {
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                StopPlayerAnimation(self);
                StartSoundEffect(PLAYER_SOUND_BARREL_EXIT, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                SetPartHeldByPlayer(self->heldObject, 0);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                StopListeningToGrabbedObject(self, self->targetNode);
                SetFlaggedLinkContactMask(self, self->targetNode, 0);
                self->heldObject = 0;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                StopListeningToGrabbedObject(self, self->targetTrack);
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
            self->cameraSpringMode = CAMERA_SPRING_NORMAL;
            if (self->soundLevelEntry != 0) {
                ReleaseSoundLevel((SoundLevelEntry*)(self->soundLevelEntry));
                self->soundLevelEntry = 0;
            }
            BaseObject* object = self->invisibilityObject;
            RemoveFromParentIfAny(object);
            break;
        }
        // Out of a script's hold: anchors and contacts back to normal.
        case PLAYER_STATE_SCRIPTED:
            SetColliderAnchors(self, 0, 0, 3, 0);
            SetColliderTreeContactsDropped(self, 0);
            break;
        // Out of a dive: forget its target and take the dive's attack volume out.
        case PLAYER_STATE_DIVE: {
            BaseObject* object = self->attackVolumes[ATTACK_VOLUME_DIVE];
            self->aimTarget = 0;
            self->boundObject = 0;
            RemoveFromParentIfAny(object);
            break;
        }
        // Binocucom down: give the camera back and close the screen if it is open.
        case PLAYER_STATE_BINOCUCOM:
            RemoveCameraControllers(g_camera, 0xF, 6, &g_camera->targetController, self, 0);
            if (D_00270454 != 0) {
                PopStackElement(&g_elementStack);
            }
            break;
        // Out of a key scene: forget who started it and let the player's mode go.
        case PLAYER_STATE_KEY_SCENE:
            self->walkerHost = 0;
            self->desc05()->setMode(self, 0);
            break;
        // Standing attacks end in their running forms; a recoil just ends.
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
        // Out of a roll: the normal collider flag, hook and followed mesh again.
        case PLAYER_STATE_ROLL:
            self->colliderFlags &= ~COLLIDER_FLAG_SPHERE;
            self->hook = self->savedHook;
            if (self->stateNodes[PLAYER_STATE_ROLL] != 0) {
                SetTurningColliderFollowedMesh(self, (Collider*)self->stateNodes[PLAYER_STATE_ROLL], 1);
            }
            break;
        }

        // Entering the new state: its state graph entry, part layers and set-up.
        switch (state) {
        // A hard landing after a long fall plays its own entry.
        case PLAYER_STATE_STAND:
            walkerEntry = PLAYER_WALKER_ENTRY_STAND;
            self->edgeEntered = 0;
            walkerGraph = self->stateGraph;
            if (self->state == PLAYER_STATE_AIR) {
                s32 late = self->landHard;
                if (late == -1) {
                    f32 limit = 0.95f;
                    if (self->subState == PLAYER_SUBSTATE_DOUBLE_JUMP) {
                        limit = 1.25f;
                    }
                    late = limit < g_gameClock.time - self->stateStartTime;
                }
                if (late == 1 && FindStateEntryIndex((StateGraph*)walkerGraph, PLAYER_WALKER_ENTRY_LAND_HARD)) {
                    walkerEntry = PLAYER_WALKER_ENTRY_LAND_HARD;
                } else if (FindStateEntryIndex((StateGraph*)walkerGraph, PLAYER_WALKER_ENTRY_LAND)) {
                    walkerEntry = PLAYER_WALKER_ENTRY_LAND;
                }
            }
            partLayers = PLAYER_PART_LAYER_RIG | PLAYER_PART_LAYER_FEET;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        // Running and the eight-way walk play their blends.
        case PLAYER_STATE_RUN:
            stateAnim = self->sixWayBlend;
            break;
        case PLAYER_STATE_WALK_EIGHT_WAY:
            stateAnim = self->eightWayBlend;
            break;
        // Into the air: a jump kind if none was given, no double jump yet, no landing decided.
        case PLAYER_STATE_AIR:
            if (self->jumpKind == PLAYER_JUMP_KIND_NONE) {
                self->jumpKind = PLAYER_JUMP_KIND_STANDING;
            }
            self->landHard = -1;
            self->canDoubleJump = 0;
            self->f249C = F32_MAX;
            break;
        // Onto a hook: the swing blend at its middle, the arm and cane held on the hook, facing
        // the way the hook allows (or the stick picks), and a link to whatever moves the hook.
        case PLAYER_STATE_SWING: {
            self->linkReturnState = -1;
            self->linkTowardRamp = self->linkMoveRamp = 1.0f;
            stateAnim = self->linkBlend;
            self->linkPushTime = g_gameClock.time;
            animStart = 0.5f;
            SetTurningColliderLinkFlag(self, 0);
            animSpeed = 0.0f;
            HoldHookPoses(self);
            Vec4 pos;
            Mat3 rotA;
            Mat3 rotB;
            f32 heading;
            ComputePlayerLinkPose(self, &pos, &rotA, &rotB);
            Vu0::Q(self->linkPoseOffset) = Vu0::Sub(Vu0::Q(self->armPartB->pos), Vu0::Q(pos));
            MultiplyMatrices3x3(&rotA, &self->armPartB->rot, &self->linkArmRotation);
            MultiplyMatrices3x3(&rotB, &self->cane->rot, &self->linkCaneRotation);
            ListenToGrabbedObject(self, self->boundObject);
            GetLinkedObjectHeading(self, &heading);
            f32 back = WrapAngle(heading + PI);
            s32 kind = SWING_FACING_FORWARD;
            if (self->boundObject != 0) {
                kind = self->boundObject->swingFacing;
            }
            switch (kind) {
            case SWING_FACING_REVERSED:
                self->heading = back;
                self->linkReversed = 1;
                break;
            case SWING_FACING_FORWARD:
                self->heading = heading;
                self->linkReversed = 0;
                break;
            case SWING_FACING_BY_STICK:
                if (__builtin_fabsf(WrapAngle(heading - self->stickHeading)) < HALF_PI) {
                    self->heading = heading;
                    self->linkReversed = 0;
                } else {
                    self->heading = back;
                    self->linkReversed = 1;
                }
                break;
            }
            u128 zero = Vu0::Zero();
            entrySound = self->boundObject->grabSound;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_HOOK);
            for (Collider* collider = (Collider*)self->boundObject->parent; collider != 0; collider = (Collider*)collider->parent) {
                if (collider->desc->flags & CLASS_FLAG_COLLIDER) {
                    if ((collider->linearAnchorMode != 3 && collider->positionAttachment != 0 && collider->positionAttachment->positionMode == 1) ||
                        (collider->angularAnchorMode != 3 && collider->orientationAttachment != 0 && collider->orientationAttachment->rotationMode == 1)) {
                        ColliderAttachment* attachment = TakeAttachRecord(self->world);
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
        // Onto a climbing path: which way up he climbs (fixed, or by the path's slope), his
        // place on it kept off the ends, and the offset of his hands to the path.
        case PLAYER_STATE_CLIMB: {
            ListenToGrabbedObject(self, self->aimCurve);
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
            f32 len = self->aimCurvePos;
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
            entrySound = self->aimCurve->grabSound;
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(pathPoint));
            break;
        }
        // Onto a ledge: the grab clip and the slack between his hands and the ledge point.
        case PLAYER_STATE_LEDGE_HANG: {
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            entrySound = PLAYER_SOUND_LEDGE_GRAB;
            SetFlaggedLinkContactMask(self, (BaseObject*)self->ledgeCollider, 1);
            Vec4 pos;
            Mat3 frame;
            Vec4 minusOne;
            TransformPointBetweenFrames((PlacedObject*)self->ledgeCollider, 0, (Vec4*)self->ledgeLocalPoint, &pos);
            Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
            Vu0::Q(frame.r[0]) = Vu0::MulX(Vu0::Q(self->ledgeOffset), Vu0::Q(minusOne));
            BuildPerpendicularPair(&frame.r[0], &frame.r[1], &g_unitZVector, &g_unitZVector);
            Vu0::Q(pos) = Vu0::Sub(Vu0::Q(pos), Vu0::Rotate(frame, Vu0::Q(self->ledgeHandOffset)));
            stateAnim = self->ledgeGrabAnim;
            Vu0::Q(self->ledgeSlack) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(pos));
            self->pathPoseOffset = g_zeroVector;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        }
        // Hurt: the tail chains hang under the hurt gravity, motion stops, the cane goes away, no pickups.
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
            self->pulseFadeStart = F32_MAX;
            break;
        // Into a Circle move: its own set-up, and the world's sound turned down in a barrel, at the vault, sneaking or invisible.
        case PLAYER_STATE_CONTEXT: {
            s32 loud = 0;
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                StopPlayerAnimation(self);
                StartSoundEffect(PLAYER_SOUND_BARREL_ENTER, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                loud = 1;
                SetPartHeldByPlayer(self->heldObject, 1);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                ListenToGrabbedObject(self, self->targetNode);
                SetFlaggedLinkContactMask(self, self->targetNode, 1);
                partLayers = PLAYER_PART_LAYER_RIG;
                break;
            case PLAYER_CONTEXT_MODE_RAIL: {
                Rail* track = self->targetTrack;
                partLayers = PLAYER_PART_LAYER_RIG;
                ListenToGrabbedObject(self, track);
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
                BaseObject* object = self->invisibilityObject;
                if (object != 0) {
                    object->desc->addToParent(object);
                    loud = 1;
                }
                if (HasNoAlertedGuardSquad(self)) {
                    StartSoundEffect(PLAYER_SOUND_CIRCLE_MOVE, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
                } else {
                    StartSoundEffect(PLAYER_SOUND_CIRCLE_REFUSED, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
                }
                break;
            }
            case PLAYER_CONTEXT_MODE_SNEAK:
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                loud = 1;
                if (self->state != PLAYER_STATE_AIR || (self->subState != PLAYER_SUBSTATE_LEAP_TO_CURVE && self->subState != PLAYER_SUBSTATE_LEAP_TO_POINT)) {
                    StartSoundEffect(PLAYER_SOUND_CIRCLE_MOVE, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
                }
                break;
            }
            self->onOffPhase = -1;
            if (loud) {
                self->soundLevelEntry = PushSoundLevel(-20);
            }
            break;
        }
        // Key scene: face whoever started it, or the camera.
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
        // Held by a script: anchored, contacts dropped, motion stopped.
        case PLAYER_STATE_SCRIPTED:
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            SetColliderAnchors(self, 3, 0, 3, 0);
            SetColliderTreeContactsDropped(self, 1);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->groundContact = 0;
            break;
        // Dive on the ground: aim it ahead.
        case PLAYER_STATE_DIVE:
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            self->foundNodeCount = 0;
            AimPlayerDiveAhead(self);
            break;
        // Binocucom: stand still.
        case PLAYER_STATE_BINOCUCOM:
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        // Roll: a ball of the roll radius with no hook, following no mesh.
        case PLAYER_STATE_ROLL:
            self->savedHook = self->hook;
            self->hook = 0;
            self->colliderFlags |= COLLIDER_FLAG_SPHERE;
            self->sphereRadius = g_rollRadius;
            if (self->stateNodes[PLAYER_STATE_ROLL] != 0) {
                SetTurningColliderFollowedMesh(self, 0, 0);
            }
            self->headingVelocity = g_zeroVector;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            break;
        // The mine, decoy and stun power-ups: stand still; the decoy is spawned and let go, the decoy and stun play their clips.
        case PLAYER_STATE_MINE:
            self->headingVelocity = g_zeroVector;
            break;
        case PLAYER_STATE_DECOY: {
            BaseObject* object = self->decoy;
            if (IsObjectAttached(object)) {
                TakeCountedColliderTouch(self->decoy, self, 1);
            }
            // The decoy is read from its field before each call, as retail does: one local read
            // once drops the reloads.
            object = self->decoy;
            object->desc->addToParent(object);
            object = self->decoy;
            object->desc->reparent(object, self);
            object = self->decoy;
            object->desc->removeFromParent(object);
            stateAnim = self->decoyAnim;
            self->headingVelocity = g_zeroVector;
            break;
        }
        case PLAYER_STATE_STUN:
            stateAnim = self->stunAnim;
            self->headingVelocity = g_zeroVector;
            break;
        }
        ReleaseFarPlayerLinks(self);
    }

    // Leaving the old sub-state.
    if (self->subState != sub) {
        switch (self->subState) {
        // Sneak movement over: the blend's half is chosen afresh next time.
        case PLAYER_SUBSTATE_CONTEXT_SNEAK:
            self->eightWayHalf = -1;
            break;
        // Out of the barrel: let go of it.
        case PLAYER_SUBSTATE_BARREL_EXIT: {
            DropHeldPart(self);
            break;
        }
        // The barrel leap over: keep the barrel only if he is now in it, and let the leap's pose go.
        case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_BARREL) {
                DropHeldPart(self);
            }
            SetSelfPoseMode(self, -1);
            self->headingVelocity = g_zeroVector;
            break;
        // The leap to a target over: release the target and the leap's pose.
        case PLAYER_SUBSTATE_LEAP_TO_TARGET:
            if (self->leapTarget != 0) {
                Collider* collider = (Collider*)self->leapTarget->target;
                if (collider != 0) {
                    collider->partMode = 0;
                }
                self->leapTarget = 0;
            }
            SetSelfPoseMode(self, -1);
            self->headingVelocity = g_zeroVector;
            break;
        // The leaps to spires, rails, curves and points over: keep the target only if he now uses it as such.
        case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_SPIRE) {
                self->targetNode = 0;
            }
            SetSelfPoseMode(self, -1);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_RAIL:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_RAIL) {
                self->targetTrack = 0;
            }
            SetSelfPoseMode(self, -1);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != self->targetPoint->sneakMode) {
                self->targetPoint = 0;
            }
            SetSelfPoseMode(self, -1);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != self->targetCurve->sneakMode) {
                self->targetCurve = 0;
            }
            SetSelfPoseMode(self, -1);
            break;
        // An air attack over: forget its target unless the cane still holds it, take its volumes out.
        case PLAYER_SUBSTATE_JUMP_ATTACK:
        case PLAYER_SUBSTATE_DIVE_COLLECTION: {
            if (self->caneMode == PLAYER_CANE_MODE_NONE) {
                self->aimTarget = 0;
                self->boundObject = 0;
            }
            BaseObject* object = self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
            RemoveFromParentIfAny(object);
            object = self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
            RemoveFromParentIfAny(object);
            break;
        }
        // Tossed to safety over: contacts back, the touch record cleared; every leap lets its pose go.
        case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
            SetColliderTreeContactsDropped(self, 0);
            FillMemory(&self->touchedObject, 0, 0x20);
        case PLAYER_SUBSTATE_LEAP_TO_HOOK:
        case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
            SetSelfPoseMode(self, -1);
            break;
        // Path grab over: the cane goes to its climb mode.
        case PLAYER_SUBSTATE_CLIMB_GRAB:
            if (state == PLAYER_STATE_CLIMB) {
                SetPlayerCaneMode(self, self->climbGrabAnim != 0 ? PLAYER_CANE_MODE_CLIMB_GRAB : PLAYER_CANE_MODE_CLIMB);
            }
            break;
        // Binocucom look over: the world's sounds back to full.
        case PLAYER_SUBSTATE_BINOCUCOM_LOOK: {
            f32 full = 1.0f;
            SetVolumeChannelFactor(5, 0, full);
            SetVolumeChannelFactor(5, 1, full);
            break;
        }
        // Out of water: the tail hangs normally again.
        case PLAYER_SUBSTATE_WATER_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_DROWN:
            self->tailChain->gravity = g_zeroVector;
            break;
        // Key collected over: let the forced on/off object go.
        case PLAYER_SUBSTATE_KEY_COLLECTED:
            if (self->forcedOnOffObject != 0) {
                SetOnOffObjectForcedState(self->forcedOnOffObject, 0);
                self->forcedOnOffObject = 0;
            }
            break;
        // Roll over: take the electric roll's volume out.
        case PLAYER_SUBSTATE_ROLL: {
            BaseObject* object = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
            RemoveFromParentIfAny(object);
            break;
        }
        }

        // Entering the new sub-state: mostly the clip (or state graph entry) and sound to play.
        switch (sub) {
        case PLAYER_SUBSTATE_NONE:
            break;
        // Jump: start time, speed and velocity from the stick; the clip and speed by where it started.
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
            StartSoundEffect(PLAYER_SOUND_JUMP, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            ComputePlayerJumpVelocity(self, &velocity);
            switch (self->jumpKind) {
            case PLAYER_JUMP_KIND_FROM_HOLD:
                stateAnim = self->jumpAnimFromHold;
                break;
            case PLAYER_JUMP_KIND_FROM_LEDGE:
                self->jumpSpeed *= g_jumpKind4SpeedScale;
                stateAnim = self->jumpAnimFromHold;
                break;
            case PLAYER_JUMP_KIND_3:
                self->jumpSpeed *= g_jumpKind3SpeedScale;
                stateAnim = self->jumpAnimFromHold;
                break;
            case PLAYER_JUMP_KIND_STANDING:
            case PLAYER_JUMP_KIND_RUNNING:
                if (self->jumpKind == PLAYER_JUMP_KIND_RUNNING) {
                    stateAnim = self->jumpAnimRunning;
                } else {
                    stateAnim = self->jumpAnimDefault;
                }
                break;
            }
            if (stateAnim == 0) {
                stateAnim = self->jumpAnimDefault;
            }
            if (self->jumpKind == PLAYER_JUMP_KIND_FROM_LEDGE && self->stickLevel == 0.0f) {
                ComputePolarOffset((Vec3*)&velocity, self->heading, 100.0f, velocity.z);
                self->jumpStickPhase = 3;
            } else {
                ComputePolarOffset((Vec3*)&velocity, self->stickHeading, self->jumpSpeed * self->stickLevel, velocity.z);
            }
            self->desc02()->setVelocity(self, &velocity);
            break;
        }
        // Still rising: keep the jump's clip playing.
        case PLAYER_SUBSTATE_JUMP_RISE:
            keepPlaying = 1;
            break;
        // Falling: after a rise keep the clip; otherwise the jump clip from its fall marker.
        case PLAYER_SUBSTATE_FALL:
            if (self->subState != PLAYER_SUBSTATE_JUMP_RISE && self->subState != PLAYER_SUBSTATE_BARREL_EXIT) {
                switch (self->jumpKind) {
                case PLAYER_JUMP_KIND_FROM_HOLD:
                case PLAYER_JUMP_KIND_3:
                case PLAYER_JUMP_KIND_FROM_LEDGE:
                    stateAnim = self->jumpAnimFromHold;
                    break;
                case PLAYER_JUMP_KIND_STANDING:
                    stateAnim = self->jumpAnimDefault;
                    break;
                case PLAYER_JUMP_KIND_RUNNING:
                    stateAnim = self->jumpAnimRunning;
                    break;
                }
                animStart = GetAnimationMarkerTime((Animation*)stateAnim, JUMP_CLIP_MARKER_FALL);
            } else {
                keepPlaying = 1;
            }
            break;
        // Leaping into a barrel: the leap carries him (pose mode 4), the barrel stops colliding.
        case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
            SetSelfPoseMode(self, 4);
            if (self->state == PLAYER_STATE_AIR) {
                keepPlaying = 1;
            } else {
                stateAnim = self->jumpAnimDefault;
            }
            InitContactPairFlags(self->heldObject->world, self->heldObject);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        // Leaping to a target: carried by the leap, the target's part told he is coming.
        case PLAYER_SUBSTATE_LEAP_TO_TARGET: {
            SetSelfPoseMode(self, 4);
            // The same if/else as case 4's: here stateAnim is set again below, so the else is dead and
            // flow deletes it, but it keeps jump.c from turning a lone `keepPlaying = 1` into a
            // conditional move, as retail's branch shows (docs/TOOLCHAIN.md, "Conditional moves").
            if (self->state == PLAYER_STATE_AIR) {
                keepPlaying = 1;
            } else {
                stateAnim = self->jumpAnimDefault;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            Collider* collider = (Collider*)self->leapTarget->target;
            stateAnim = self->leapAnim;
            if (collider != 0) {
                collider->partMode = 3;
            }
            break;
        }
        // Leaping up to a spire or a rail: an upward boost with its own sound.
        case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
        case PLAYER_SUBSTATE_LEAP_TO_RAIL: {
            Vec4 velocity;
            ComputeUpwardBoostVelocity(self, &velocity);
            self->desc02()->setVelocity(self, &velocity);
            SetSelfPoseMode(self, 4);
            stateAnim = self->leapAnim;
            self->canDoubleJump = 0;
            AsStoredVec(self->headingVelocity) = Vu0::Vec::Zero();
            StartSoundEffect(PLAYER_SOUND_LEAP, 0, 0, 0, 3000.0f, 300.0f, g_soundEffect50Volume, g_soundEffect50Pitch, 0.0f, 0, 0);
            break;
        }
        // Leaping to a curve, point, hook or path: carried by the leap, the clip kept.
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
        case PLAYER_SUBSTATE_LEAP_TO_HOOK:
        case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
            keepPlaying = 1;
            SetSelfPoseMode(self, 4);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->canDoubleJump = 0;
            if (sub == PLAYER_SUBSTATE_LEAP_TO_CURVE || sub == PLAYER_SUBSTATE_LEAP_TO_POINT) {
                StartSoundEffect(PLAYER_SOUND_CIRCLE_MOVE, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
            }
            break;
        // Out of a barrel: thrown up out of it.
        case PLAYER_SUBSTATE_BARREL_EXIT: {
            Vec4 velocity;
            stateAnim = self->barrelExitAnim;
            Vu0::Q(velocity) = Vu0::Add(Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::Scalar(Fpu::Sqrt(self->gravityScale) * 800.0f)), Vu0::Q(self->velocity));
            self->desc02()->setVelocity(self, &velocity);
            self->canDoubleJump = 1;
            break;
        }
        // Launched: a ballistic flight the stick only steers.
        case PLAYER_SUBSTATE_LAUNCHED:
            self->canDoubleJump = 1;
            self->steerKeepsDirection = 1;
            self->jumpStickPhase = 2;
            self->jumpSpeed = g_jumpSpeedBase * Fpu::Sqrt(self->gravityScale);
            self->steerDirection = self->velocity;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->groundContact = 0;
            stateAnim = self->jumpAnimDefault;
            self->steerDirection.z = 0.0f;
            break;
        // Tossed to safety: the knock-back clip after a hit, faced along the flight if a target vector threw him.
        case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
            self->canDoubleJump = 1;
            self->groundContact = 0;
            if (self->hitCounted != 0) {
                stateAnim = self->subStateAnims[PLAYER_SUBSTATE_KNOCKED_BACK];
            } else {
                stateAnim = self->jumpAnimDefault;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            if (self->touchedObject != 0 && IsObjectOfKind((BaseObject*)self->touchedObject, CLASS_TARGET_VECTOR)) {
                self->heading = ArctangentOfRatio(self->velocity.y, self->velocity.x);
                TurnColliderTowardHeading(self);
            }
            SetSelfPoseMode(self, 4);
            SetColliderTreeContactsDropped(self, 1);
            self->groundContact = 0;
            break;
        // Jump attack: the cane strike for a set time, aimed ahead.
        case PLAYER_SUBSTATE_JUMP_ATTACK:
            self->foundNodeCount = 0;
            self->steerKeepsDirection = 1;
            entrySound = PLAYER_SOUND_JUMP_ATTACK;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            stateAnim = self->jumpAttackAnim;
            AimPlayerJumpAttackAhead(self);
            self->caneModeEndTime = g_gameClock.time + g_jumpAttackStrikeDuration;
            break;
        // Dive Collection in the air: its clip.
        case PLAYER_SUBSTATE_DIVE_COLLECTION:
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->steerKeepsDirection = 1;
            self->foundNodeCount = 0;
            stateAnim = self->markerAnim;
            break;
        // Double jump: a second upward boost.
        case PLAYER_SUBSTATE_DOUBLE_JUMP: {
            Vec4 velocity;
            self->canDoubleJump = 0;
            stateAnim = self->doubleJumpAnim;
            ComputeUpwardBoostVelocityUnitSlope(self, &velocity);
            self->desc02()->setVelocity(self, &velocity);
            break;
        }
        // A Circle move idling or turning into place: the idle clip of its mode (or the state graph's entry).
        case PLAYER_SUBSTATE_CONTEXT_IDLE:
        case PLAYER_SUBSTATE_CONTEXT_ENTER:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                stateAnim = self->sneakIdleAnim;
                break;
            case PLAYER_CONTEXT_MODE_BARREL:
                stateAnim = self->barrelIdleAnim;
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                stateAnim = self->sneakReversedIdleAnim;
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                walkerGraph = self->stateGraph;
                walkerEntry = PLAYER_WALKER_ENTRY_SPIRE_ENTER;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                if (self->targetTrack->slides != 0 && self->pathLeanBlend != 0) {
                    stateAnim = self->pathLeanBlend;
                    self->pathLean = self->pathLeanRate = 0.0f;
                } else {
                    walkerGraph = self->stateGraph;
                    walkerEntry = PLAYER_WALKER_ENTRY_RAIL_ENTER;
                }
                partLayers = PLAYER_PART_LAYER_RIG | PLAYER_PART_LAYER_FEET;
                break;
            case PLAYER_CONTEXT_MODE_REACH:
                stateAnim = self->reachIdleAnim;
                break;
            case PLAYER_CONTEXT_MODE_VAULT:
                stateAnim = 0;
                break;
            }
            break;
        // Sneaking: the sneak blend, and the on/off object the sneak drives along the curve or around the point.
        case PLAYER_SUBSTATE_CONTEXT_SNEAK:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                animSpeed = 2.0f;
                stateAnim = self->sneakBlend;
                if (self->forcedOnOffObject == 0) {
                    // The curve's and the point's picks stay written out: one helper for the whole
                    // pick (returning whether the player's own was taken) moves code.
                    if (self->targetCurve != 0) {
                        TargetCurve* object = self->targetCurve;
                        if (object->sneakUsesOnOffObject == 0) {
                            self->forcedOnOffObject = 0;
                        } else if (object->target != 0) {
                            self->forcedOnOffObject = (OnOffObject*)object->target;
                        } else {
                            TakeOwnSneakOnOffObject(self, self->targetCurve);
                            self->forcedOnOffObject->curve = self->targetCurve->curve;
                        }
                    } else if (self->targetPoint != 0) {
                        TargetPoint* object = self->targetPoint;
                        if (object->sneakUsesOnOffObject == 0) {
                            self->forcedOnOffObject = 0;
                        } else if (object->target != 0) {
                            self->forcedOnOffObject = (OnOffObject*)object->target;
                        } else {
                            TakeOwnSneakOnOffObject(self, self->targetPoint);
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
                animSpeed = 1.75f;
                stateAnim = self->sneakReversedBlend;
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                stateAnim = self->eightWayBlend;
                break;
            }
            break;
        // Moving in a barrel, invisible or on a rail: its blend.
        case PLAYER_SUBSTATE_CONTEXT_MOVE:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                stateAnim = self->barrelBlend;
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                stateAnim = self->sixWayBlend;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                stateAnim = self->railBlend;
                break;
            }
            break;
        // Sub-states nothing sets: one clip each for the two sneaks.
        case PLAYER_SUBSTATE_CONTEXT_SNEAK_19:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                stateAnim = self->fB2C;
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                stateAnim = self->fC3C;
                break;
            }
            break;
        case PLAYER_SUBSTATE_CONTEXT_SNEAK_18:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                stateAnim = self->fB28;
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                stateAnim = self->fC38;
                break;
            }
            break;
        // Grabbing a path: its grab clip, or the turn clip from its middle at half speed.
        case PLAYER_SUBSTATE_CLIMB_GRAB:
            stateAnim = self->pathGrabAnim;
            if (stateAnim == 0) {
                stateAnim = self->pathTurnAnim;
                animStart = ((Animation*)stateAnim)->length * 0.5f;
                animSpeed = 0.5f;
            }
            self->pathSpeedEased = 0.0f;
            break;
        // Climbing: idle, forward and backward (the same blend run backward), and turning round.
        case PLAYER_SUBSTATE_CLIMB_IDLE:
            stateAnim = self->pathIdleAnim;
            break;
        case PLAYER_SUBSTATE_CLIMB_FORWARD:
            stateAnim = self->pathBlendItem;
            break;
        case PLAYER_SUBSTATE_CLIMB_BACKWARD:
            stateAnim = self->pathBlendItem;
            animSpeed = -1.0f;
            break;
        case PLAYER_SUBSTATE_CLIMB_TURN:
            stateAnim = self->pathTurnAnim;
            self->pathFlipped = !self->pathFlipped;
            break;
        // Key scene: the scene's clip; a collected key forces its on/off object, the unlock sets the player's mode.
        case PLAYER_SUBSTATE_KEY_COLLECTED:
        case PLAYER_SUBSTATE_KEY_EFFECT:
        case PLAYER_SUBSTATE_KEY_UNLOCK:
            stateAnim = self->subStateAnims[sub];
            if (sub == PLAYER_SUBSTATE_KEY_COLLECTED && self->keyCollectedOnOffObject != 0) {
                self->forcedOnOffObject = self->keyCollectedOnOffObject;
                SetOnOffObjectForcedState(self->keyCollectedOnOffObject, 1);
            }
            if (sub == PLAYER_SUBSTATE_KEY_UNLOCK) {
                self->desc05()->setMode(self, 3);
            }
            PopActiveSequenceElement(self->world);
            break;
        // Dive on the ground: its clip and sound.
        case PLAYER_SUBSTATE_DIVE:
            stateAnim = self->diveAnim;
            entrySound = PLAYER_SOUND_DIVE;
            break;
        case PLAYER_SUBSTATE_DIVE_32:
            stateAnim = self->f25BC;
            break;
        // Binocucom up: raise clip and the Binocucom camera.
        case PLAYER_SUBSTATE_BINOCUCOM_RAISE:
            if (self->binocucomRaiseAnim != 0) {
                stateAnim = self->binocucomRaiseAnim;
            }
            PushCameraController(g_camera, 6, &g_camera->targetController, self, 0);
            break;
        // Looking through the Binocucom: the world quieter, the camera's sounds, the screen with any caption.
        case PLAYER_SUBSTATE_BINOCUCOM_LOOK: {
            f32 dim = 0.6f;
            SetVolumeChannelFactor(5, 0, dim);
            SetVolumeChannelFactor(5, 1, dim);
            StartCameraSounds(&g_camera->targetController);
            RequestCameraSnap(g_camera, 0);
            ((PalBinocucomScreen*)&g_binocucomScreen)->sequence = self->pendingCaption;
            self->pendingCaption = 0;
            PushStackElement(&g_elementStack, &g_binocucomScreen);
            break;
        }
        // Binocucom down: lower clip, the camera given back.
        case PLAYER_SUBSTATE_BINOCUCOM_LOWER:
            if (self->binocucomLowerAnim != 0) {
                stateAnim = self->binocucomLowerAnim;
            }
            RemoveCameraControllers(g_camera, 0xF, 6, &g_camera->targetController, self, 0);
            RequestCameraSnap(g_camera, 0);
            break;
        // Water, the knocked-down death, collapse and drowning: the sub-state's clip, the tail floating in water.
        case PLAYER_SUBSTATE_WATER_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_KNOCKED:
        case PLAYER_SUBSTATE_DEATH_COLLAPSE:
        case PLAYER_SUBSTATE_DEATH_DROWN:
            if (sub == PLAYER_SUBSTATE_DEATH_KNOCKED) {
                u128 vel = Vu0::Q(self->velocity);
                if (-250.0f < Vu0::ToFloatMoved(Vu0::Dot(vel, Vu0::Q(self->headingMatrix.r[0])))) {
                    // Not knocked backward fast: he collapses where he stands.
                    sub = PLAYER_SUBSTATE_DEATH_COLLAPSE;
                } else {
                    // Knocked back: turn him partly to face away from his flight, by a share his speed sets.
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
                    self->heading = WrapAngle(self->heading + WrapAngle(ArctangentOfRatio(self->velocity.y, self->velocity.x) + PI - self->heading) * clamped);
                    TurnColliderTowardHeading(self);
                }
            }
            stateAnim = self->subStateAnims[sub];
            if (sub == PLAYER_SUBSTATE_DEATH_DROWN || sub == PLAYER_SUBSTATE_WATER_SURVIVE) {
                if (self->tailChain != 0) {
                    self->tailChain->gravity = *(Vec4*)g_waterChainGravity;
                }
            }
            if (sub == PLAYER_SUBSTATE_DEATH_DROWN) {
                FaceCamera(self);
            }
            break;
        // Fell into a pit: face the camera.
        case PLAYER_SUBSTATE_PIT_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_PIT: {
            FaceCamera(self);
            stateAnim = self->subStateAnims[sub];
            break;
        }
        // Recovering or knocked down or back: the sub-state's clip.
        case PLAYER_SUBSTATE_HURT_RECOVER:
        case PLAYER_SUBSTATE_KNOCKED_DOWN:
        case PLAYER_SUBSTATE_KNOCKED_BACK:
            stateAnim = self->subStateAnims[sub];
            break;
        // Sinking: no spin, facing the way he faces.
        case PLAYER_SUBSTATE_SINK_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_SINK:
            self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
            self->heading = self->stickHeading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
            stateAnim = self->subStateAnims[sub];
            break;
        // Shocked or burned: the clip played once (frozen when so set).
        case PLAYER_SUBSTATE_HURT_SHOCKED:
        case PLAYER_SUBSTATE_HURT_BURNED:
            animFlags = 0;
            self->heading = self->stickHeading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
            stateAnim = self->subStateAnims[sub];
            if (g_freezeShockedAnimation != 0) {
                animSpeed = 0.0f;
            }
            break;
        // Swinging: the swing blend from its middle, held there; kept if already playing.
        case PLAYER_SUBSTATE_SWING_PUSH_TOWARD:
        case PLAYER_SUBSTATE_SWING:
        case PLAYER_SUBSTATE_SWING_PUSH_AWAY:
            if (self->stateAnimPlayer != 0 && (void*)self->stateAnimPlayer->key == self->linkBlend) {
                keepPlaying = 1;
                break;
            }
            stateAnim = self->linkBlend;
            animSpeed = 0.0f;
            animStart = ((Animation*)stateAnim)->length * 0.5f;
            break;
        // Hanging still on a hook: the state graph's entry.
        case PLAYER_SUBSTATE_SWING_HANG_STILL:
            walkerGraph = self->stateGraph;
            walkerEntry = PLAYER_WALKER_ENTRY_SWING_HANG_STILL;
            break;
        // Rolling: at least the roll's start speed, spinning to match.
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
            stateAnim = self->rollAnim;
            if (self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL] != 0) {
                if (GetUsableVaultRewards() & VAULT_REWARD_ELECTRIC_ROLL) {
                    BaseObject* object = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
                    object->desc->addToParent(object);
                }
            }
            break;
        }
        // Airborne in the roll and at its end: the roll clip.
        case PLAYER_SUBSTATE_ROLL_AIRBORNE:
        case PLAYER_SUBSTATE_ROLL_END:
            stateAnim = self->rollAnim;
            break;
        case PLAYER_SUBSTATE_MINE_DROP:
            stateAnim = self->mineDropAnim;
            break;
        case PLAYER_SUBSTATE_MINE_DETONATE:
            stateAnim = self->mineDetonateAnim;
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
    SetPlayerPartLayers(self, partLayers);
    if (entrySound != -1) {
        StartSoundEffect(entrySound, 0, 0, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
    if (!keepPlaying) {
        StopPlayerAnimation(self);
        if (stateAnim != 0) {
            AnimationArgument args[2];
            AnimationArgument* arg = args;
            if (self->heldObject != 0) {
                arg->id = ANIM_ARG_HELD_OBJECT;
                arg->value = self->heldObject;
                arg++;
            }
            CreateAnimationPlayer((Animation*)stateAnim, self, arg - args, (TargetBinding*)args, animFlags, (AnimationPlayer**)&self->stateAnimPlayer, animStart, animSpeed);
        } else if (walkerGraph != 0) {
            self->stateWalker = CreateStateWalker((StateGraph*)walkerGraph, self, walkerEntry, animFlags);
        }
    }
}
