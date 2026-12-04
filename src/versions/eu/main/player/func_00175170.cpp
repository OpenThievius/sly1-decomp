// SPDX-License-Identifier: CC0-1.0
// PAL: the caption box's child sits at 0x5B0 (not 0x324).
// The player's words by offset, as player.cpp wrote them before its fields were named.
#define PS(T, o) (*(T*)((u8*)self + (o)))
struct CaptionBox_175170_eu {
    u8 pad000[0x5B0];
    void* child;            // 0x5B0
};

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
    if (self->state != state) {
        switch (self->state) {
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
                void* m = 0;
                switch (state) {
                case PLAYER_STATE_CONTEXT:
                    switch (self->contextMode) {
                    case PLAYER_CONTEXT_MODE_RAIL:
                    case PLAYER_CONTEXT_MODE_SPIRE:
                        m = PS(void*, 0x2720);
                        break;
                    case PLAYER_CONTEXT_MODE_SNEAK:
                    case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                    case PLAYER_CONTEXT_MODE_INVISIBLE:
                    case PLAYER_CONTEXT_MODE_REACH:
                    case PLAYER_CONTEXT_MODE_VAULT:
                        m = PS(void*, 0x271C);
                        break;
                    }
                    break;
                case PLAYER_STATE_STAND:
                case PLAYER_STATE_RUN:
                case PLAYER_STATE_WALK_EIGHT_WAY:
                case PLAYER_STATE_KEY_SCENE:
                case PLAYER_STATE_DIVE:
                case PLAYER_STATE_BINOCUCOM:
                    m = PS(void*, 0x271C);
                    break;
                }
                if (m != 0) {
                    SendEmptyMessage((MemberObject*)m);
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
                self->penalizedTarget = (void*)self->boundObject;
            }
            TriggerScriptEvent((BaseObject*)self->boundObject, 3, 0, 0);
            BaseObject* o = (BaseObject*)self->boundObject;
            o->desc->m18(o, self);
            self->previousBoundObject = self->boundObject;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            PS(Attachment*, 0x251C)->mode0 = -1;
            PS(Attachment*, 0x251C)->mode1 = -1;
            PlacedObject* p = (PlacedObject*)self->f61C;
            p->desc02()->m2B(p);
            PS(Attachment*, 0x2520)->mode1 = -1;
            p = (PlacedObject*)self->cane;
            p->desc02()->m2B(p);
            SetTurningColliderLinkFlag(self, 1);
            if (self->linkSystem != 0) {
                RemoveColliderAttachment(((ColliderAttachment*)self->linkSystem)->target, (ColliderAttachment*)self->linkSystem);
                ReleaseAttachRecords((World*)self->world, (ColliderAttachment*)self->linkSystem);
                self->linkSystem = 0;
            }
            ResetTrailRing((TrailRing*)self->trail);
            break;
        }
        case PLAYER_STATE_CLIMB: {
            if (state == PLAYER_STATE_AIR) {
                self->penalizedTarget = (void*)self->aimCurve;
            }
            TriggerScriptEvent((BaseObject*)self->aimCurve, 3, 0, 0);
            BaseObject* o = (BaseObject*)self->aimCurve;
            o->desc->m18(o, self);
            SetFlaggedLinkContactMask(self, (BaseObject*)self->aimCurve, 0);
            self->previousAimCurve = self->aimCurve;
            PS(f32, 0x2218) = PS(f32, 0x220C);
            s32 aim = PLAYER_CANE_MODE_NONE;
            if (state == PLAYER_STATE_AIR && self->climbReleaseAnim != 0) {
                aim = PLAYER_CANE_MODE_CLIMB_RELEASE;
            }
            SetPlayerCaneMode(self, aim);
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(self->pos));
            self->poseOffset.z = 0.0f;
            ResetTrailRing((TrailRing*)self->trail);
            break;
        }
        case PLAYER_STATE_LEDGE_HANG:
            SetFlaggedLinkContactMask(self, (BaseObject*)self->ledgeCollider, 0);
            self->ledgeCollider = 0;
            break;
        case PLAYER_STATE_HURT:
            PS(s32, 0x23DC) = -1;
            if (PS(void*, 0x2490) != 0) {
                AT(Vec4, PS(void*, 0x2490), 0x300) = g_zeroVector;
            }
            if (PS(void*, 0x2494) != 0) {
                AT(Vec4, PS(void*, 0x2494), 0x300) = g_zeroVector;
            }
            self->f580 = 1;
            ResetTrailRing((TrailRing*)self->trail);
            self->pulseFadeStart = g_gameTime[0];
            break;
        case PLAYER_STATE_CONTEXT: {
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                StopPlayerAnimation(self);
                StartSoundEffect(0x4E, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                SetPooledObjectPlayerHold((PooledObject*)self->heldObject, 0);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                TriggerScriptEvent((BaseObject*)self->targetNode, 3, 0, 0);
                ((BaseObject*)self->targetNode)->desc->m18((BaseObject*)self->targetNode, self);
                SetFlaggedLinkContactMask(self, (BaseObject*)self->targetNode, 0);
                self->heldObject = 0;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                TriggerScriptEvent((BaseObject*)self->targetTrack, 3, 0, 0);
                ((BaseObject*)self->targetTrack)->desc->m18((BaseObject*)self->targetTrack, self);
                SetFlaggedLinkContactMask(self, (BaseObject*)self->targetTrack, 0);
                self->heldObject = 0;
                break;
            case PLAYER_CONTEXT_MODE_REACH:
                if (self->caneMode == PLAYER_CANE_MODE_REACH && state != PLAYER_STATE_CLIMB && state != PLAYER_STATE_SWING) {
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                }
                break;
            case PLAYER_CONTEXT_MODE_VAULT: {
                PlacedObject* o = (PlacedObject*)self->targetSwitch;
                self->heading = WrapAngle(ArctangentOfRatio(o->m110.r[0].y, o->m110.r[0].x) + 1.0f);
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
                SetOnOffObjectForcedState((void*)self->forcedOnOffObject, 0);
                self->forcedOnOffObject = 0;
            }
            self->cameraSpringMode = 0;
            if (PS(void*, 0x26A4) != 0) {
                ReleaseSoundLevel((SoundLevelEntry*)(PS(void*, 0x26A4)));
                PS(void*, 0x26A4) = 0;
            }
            BaseObject* o = PS(BaseObject*, 0x272C);
            if (o != 0) {
                o->desc->m03(o);
            }
            break;
        }
        case PLAYER_STATE_SCRIPTED:
            SetColliderAnchors(self, 0, 0, 3, 0);
            SetColliderTreeContactsDropped(self, 0);
            break;
        case PLAYER_STATE_DIVE: {
            BaseObject* o = (BaseObject*)self->slotObjects[2];
            self->aimTarget = 0;
            self->boundObject = 0;
            if (o != 0) {
                o->desc->m03(o);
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
            self->desc05()->m4F(self, 0);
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
            self->flags538 &= ~((u64)1 << 40);
            self->hook = self->savedHook;
            if (self->stateNodes[13] != 0) {
                SetTurningColliderFollowedMesh(self, (Collider*)self->stateNodes[13], 1);
            }
            break;
        }

        switch (state) {
        case PLAYER_STATE_STAND:
            walkerId = PLAYER_WALKER_ENTRY_STAND;
            self->f118C = 0;
            walker = self->stateGraph;
            if (self->state == PLAYER_STATE_AIR) {
                s32 late = self->f2250;
                if (late == -1) {
                    f32 limit = 0.95f;
                    if (self->subState == PLAYER_SUBSTATE_DOUBLE_JUMP) {
                        limit = 1.25f;
                    }
                    late = limit < g_gameTime[0] - self->stateStartTime;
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
            self->f2250 = -1;
            self->canDoubleJump = 0;
            PS(f32, 0x249C) = 3.40282347e+38f;
            break;
        case PLAYER_STATE_SWING: {
            self->linkReturnState = -1;
            self->linkTowardRamp = self->linkMoveRamp = 1.0f;
            anim = self->linkBlend;
            self->linkPushTime = g_gameTime[0];
            start = 0.5f;
            SetTurningColliderLinkFlag(self, 0);
            speed = 0.0f;
            PS(Attachment*, 0x251C)->mode0 = 2;
            PS(Attachment*, 0x251C)->mode1 = 2;
            PlacedObject* p = (PlacedObject*)self->f61C;
            p->desc02()->m2B(p);
            PS(Attachment*, 0x2520)->mode1 = 2;
            p = (PlacedObject*)self->cane;
            p->desc02()->m2B(p);
            Vec4 pos;
            Mat3 rotA;
            Mat3 rotB;
            f32 heading;
            ComputePlayerLinkPose(self, &pos, &rotA, &rotB);
            Vu0::Q(PS(Vec4, 0x22F0)) = Vu0::Sub(Vu0::Q(((PlacedObject*)self->f61C)->pos), Vu0::Q(pos));
            MultiplyMatrices3x3(&rotA, &((PlacedObject*)self->f61C)->rot, &PS(Mat3, 0x2300));
            MultiplyMatrices3x3(&rotB, &((PlacedObject*)self->cane)->rot, &PS(Mat3, 0x2330));
            TriggerScriptEvent((BaseObject*)self->boundObject, 2, 0, 0);
            BaseObject* o = (BaseObject*)self->boundObject;
            o->desc->m17(o, self);
            GetLinkedObjectHeading(self, &heading);
            f32 back = WrapAngle(heading + 3.14159274f);
            s32 kind = 1;
            if (self->boundObject != 0) {
                kind = ((HookSpot*)self->boundObject)->swingFacing;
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
            sound = ((HookSpot*)self->boundObject)->grabSound;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_HOOK);
            for (Collider* c = (Collider*)self->boundObject->parent; c != 0; c = (Collider*)c->parent) {
                if (c->desc->flags & 2) {
                    if ((c->mode450 != 3 && c->positionAttachment != 0 && c->positionAttachment->mode0 == 1) ||
                        (c->mode470 != 3 && c->orientationAttachment != 0 && c->orientationAttachment->mode1 == 1)) {
                        ColliderAttachment* a = TakeAttachRecord((World*)self->world);
                        a->owner = self;
                        a->target = c;
                        AddColliderAttachment(c, a);
                        self->linkSystem = a;
                        break;
                    }
                }
            }
            Vu0::Q(self->headingVelocity) = zero;
            PlacePlayerOnLinkedObject(self);
            break;
        }
        case PLAYER_STATE_CLIMB: {
            TriggerScriptEvent((BaseObject*)self->aimCurve, 2, 0, 0);
            BaseObject* o = (BaseObject*)self->aimCurve;
            o->desc->m17(o, self);
            SetFlaggedLinkContactMask(self, (BaseObject*)self->aimCurve, 1);
            self->pathStickSide = -1;
            void* track = (void*)self->aimCurve;
            PathCurve* s = ((PathCurveObject*)track)->curve;
            s32 turn = ((TargetVector*)track)->climbFlip;
            Vec4 a;
            Vec4 b;
            switch (turn) {
            case 0:
                self->pathFlipped = 0;
                break;
            case 1:
                self->pathFlipped = 1;
                break;
            default: {
                if (s->vt->m02 != 0) {
                    ((TrackPointFn)s->vt->m02)(s, self->pathPos + g_pathProbeDistance, &a, 0);
                    if (s->vt->m02 != 0) {
                        ((TrackPointFn)s->vt->m02)(s, self->pathPos - g_pathProbeDistance, &b, 0);
                    }
                }
                TransformPointBetweenFrames((PlacedObject*)((BaseObject*)self->aimCurve)->parent, 0, &a, &a);
                TransformPointBetweenFrames((PlacedObject*)((BaseObject*)self->aimCurve)->parent, 0, &b, &b);
                Vec4 d;
                *(u128*)&d = NormalizeOrElse_175170(Vu0::Sub(Vu0::Vec::Of(a), Vu0::Vec::Of(b)), Vu0::Vec::Of(g_unitZVector)).q;
                self->pathFlipped = d.z < -g_steepSlopeThreshold;
                break;
            }
            }
            f32 len = PS(f32, 0x220C);
            self->pathPos = len;
            if (s->wrap == 0) {
                if (self->pathFlipped != 0) {
                    self->pathPos = Clamp_175170(len, s->lengths[0] + g_pathFinishMargin, s->lengths[s->count - 1] - g_pathStartMargin);
                } else {
                    self->pathPos = Clamp_175170(len, s->lengths[0] + g_pathStartMargin, s->lengths[s->count - 1] - g_pathFinishMargin);
                }
            }
            if (s->vt->m02 != 0) {
                ((TrackPointFn)s->vt->m02)(s, self->pathPos, &a, 0);
            }
            TransformPointBetweenFrames((PlacedObject*)((BaseObject*)self->aimCurve)->parent, 0, &a, &a);
            TransformPointBetweenFrames(self, 0, (Vec4*)&self->f23E0, &b);
            Vu0::Q(self->pathPoseOffset) = Vu0::Sub(Vu0::Q(a), Vu0::Q(b));
            sound = ((TargetVector*)self->aimCurve)->grabSound;
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(a));
            break;
        }
        case PLAYER_STATE_LEDGE_HANG: {
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            sound = 0x59;
            SetFlaggedLinkContactMask(self, (BaseObject*)self->ledgeCollider, 1);
            Vec4 pos;
            Mat3 m;
            Vec4 k;
            TransformPointBetweenFrames((PlacedObject*)self->ledgeCollider, 0, (Vec4*)self->ledgeLocalPoint, &pos);
            Vu0::Q(k) = Vu0::FromFloat(-1.0f);
            Vu0::Q(m.r[0]) = Vu0::MulX(Vu0::Q(self->ledgeOffset), Vu0::Q(k));
            BuildPerpendicularPair(&m.r[0], &m.r[1], &g_unitZVector, &g_unitZVector);
            Vu0::Q(pos) = Vu0::Sub(Vu0::Q(pos), Vu0::Rotate(m, Vu0::Q(self->ledgeHandOffset)));
            anim = PS(void*, 0x1038);
            Vu0::Q(self->ledgeSlack) = Vu0::Sub(Vu0::Q(self->v140), Vu0::Q(pos));
            self->pathPoseOffset = g_zeroVector;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        }
        case PLAYER_STATE_HURT:
            if (PS(void*, 0x2490) != 0) {
                AT(Vec4, PS(void*, 0x2490), 0x300) = *(Vec4*)D_00263970;
            }
            if (PS(void*, 0x2494) != 0) {
                AT(Vec4, PS(void*, 0x2494), 0x300) = *(Vec4*)D_00263970;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            self->f580 = 0;
            self->pulseFadeStart = 3.40282347e+38f;
            break;
        case PLAYER_STATE_CONTEXT: {
            s32 loud = 0;
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                StopPlayerAnimation(self);
                StartSoundEffect(0x4D, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                loud = 1;
                SetPooledObjectPlayerHold((PooledObject*)self->heldObject, 1);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                TriggerScriptEvent((BaseObject*)self->targetNode, 2, 0, 0);
                ((BaseObject*)self->targetNode)->desc->m17((BaseObject*)self->targetNode, self);
                SetFlaggedLinkContactMask(self, (BaseObject*)self->targetNode, 1);
                layers = 1;
                break;
            case PLAYER_CONTEXT_MODE_RAIL: {
                void* track = self->targetTrack;
                layers = 1;
                TriggerScriptEvent((BaseObject*)track, 2, 0, 0);
                ((BaseObject*)track)->desc->m17((BaseObject*)track, self);
                SetFlaggedLinkContactMask(self, (BaseObject*)track, 1);
                self->pathStickSide = -1;
                Vec4 dir;
                Vec4 tan;
                PathCurve* s = ((PathCurveObject*)track)->curve;
                if (s->vt->m01 != 0) {
                    ((TrackPoseFn)s->vt->m01)(s, self->trackPos, 0, &tan);
                }
                TransformDirectionBetweenFrames((PlacedObject*)((BaseObject*)track)->parent, 0, &tan, &dir);
                dir.z = 0.0f;
                AsVec_175170(dir) = NormalizeOrElse_175170(Vu0::Vec::Of(dir), Vu0::Vec::Of(g_unitXVector));
                s32 back = 1;
                if (!(Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(dir), Vu0::Q(self->m110.r[0]))) < D_00263990)) {
                    back = 0;
                }
                self->trackReversed = back;
                break;
            }
            case PLAYER_CONTEXT_MODE_VAULT:
                self->desc02()->m20(self, (Vec4*)&g_zeroVector);
                loud = 1;
                self->desc02()->m21(self, (Vec4*)&g_zeroVector);
                Vu0::Q(self->headingVelocity) = Vu0::Zero();
                ActivateSwitchedCollider(self->targetSwitch);
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE: {
                BaseObject* o = PS(BaseObject*, 0x272C);
                if (o != 0) {
                    o->desc->m02(o);
                    loud = 1;
                }
                if (HasNoAlertedAgentSquad(self)) {
                    StartSoundEffect(0x94, 0, 0, &self->v140, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
                } else {
                    StartSoundEffect(0x7E, 0, 0, &self->v140, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
                }
                break;
            }
            case PLAYER_CONTEXT_MODE_SNEAK:
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                loud = 1;
                if (self->state != PLAYER_STATE_AIR || (self->subState != PLAYER_SUBSTATE_LEAP_TO_CURVE && self->subState != PLAYER_SUBSTATE_LEAP_TO_POINT)) {
                    StartSoundEffect(0x94, 0, 0, &self->v140, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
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
            Vec4 d;
            if (self->walkerHost != 0) {
                Vu0::Q(d) = Vu0::Sub(Vu0::Q(((PlacedObject*)self->walkerHost)->v140), Vu0::Q(g_player->v140));
            } else {
                Vu0::Q(d) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(g_player->v140));
            }
            self->heading = ArctangentOfRatio(d.y, d.x);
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
            self->flags538 |= (u64)1 << 40;
            self->radius3CC = D_00262E30;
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
            BaseObject* o = (BaseObject*)self->contactOwner;
            if (IsObjectAttached(o)) {
                TakeCountedColliderTouch((CountedCollider*)self->contactOwner, self, 1);
            }
            o = (BaseObject*)self->contactOwner;
            o->desc->m02(o);
            o = (BaseObject*)self->contactOwner;
            o->desc->m15(o, self);
            o = (BaseObject*)self->contactOwner;
            o->desc->m03(o);
            anim = PS(void*, 0x274C);
            self->headingVelocity = g_zeroVector;
            break;
        }
        case PLAYER_STATE_STUN:
            anim = PS(void*, 0x2754);
            self->headingVelocity = g_zeroVector;
            break;
        }
        ReleaseFarPlayerLinks(self);
    }

    if (self->subState != sub) {
        switch (self->subState) {
        case PLAYER_SUBSTATE_CONTEXT_SNEAK:
            self->eightWayHalf = -1;
            break;
        case PLAYER_SUBSTATE_BARREL_EXIT: {
            Collider* held = (Collider*)self->heldObject;
            self->heldObject = 0;
            InitContactPairFlags(held->world, held);
            break;
        }
        case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_BARREL) {
                Collider* held = (Collider*)self->heldObject;
                self->heldObject = 0;
                InitContactPairFlags(held->world, held);
            }
            ((Attachment*)self->selfPoseSource)->mode0 = -1;
            self->desc02()->m2B(self);
            self->headingVelocity = g_zeroVector;
            break;
        case 9:
            if (self->leapTarget != 0) {
                Collider* c = (Collider*)((TargetFindingPoint*)self->leapTarget)->target;
                if (c != 0) {
                    c->partMode = 0;
                }
                self->leapTarget = 0;
            }
            ((Attachment*)self->selfPoseSource)->mode0 = -1;
            self->desc02()->m2B(self);
            self->headingVelocity = g_zeroVector;
            break;
        case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_SPIRE) {
                self->targetNode = 0;
            }
            ((Attachment*)self->selfPoseSource)->mode0 = -1;
            self->desc02()->m2B(self);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_RAIL:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_RAIL) {
                self->targetTrack = 0;
            }
            ((Attachment*)self->selfPoseSource)->mode0 = -1;
            self->desc02()->m2B(self);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != ((TargetPoint*)self->targetPoint)->sneakMode) {
                self->targetPoint = 0;
            }
            ((Attachment*)self->selfPoseSource)->mode0 = -1;
            self->desc02()->m2B(self);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != ((TargetCurve*)self->targetCurve)->sneakMode) {
                self->targetCurve = 0;
            }
            ((Attachment*)self->selfPoseSource)->mode0 = -1;
            self->desc02()->m2B(self);
            break;
        case PLAYER_SUBSTATE_JUMP_ATTACK:
        case PLAYER_SUBSTATE_DIVE_COLLECTION: {
            if (self->caneMode == PLAYER_CANE_MODE_NONE) {
                self->aimTarget = 0;
                self->boundObject = 0;
            }
            BaseObject* o = (BaseObject*)self->slotObjects[1];
            if (o != 0) {
                o->desc->m03(o);
            }
            o = (BaseObject*)self->slotObjects[3];
            if (o != 0) {
                o->desc->m03(o);
            }
            break;
        }
        case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
            SetColliderTreeContactsDropped(self, 0);
            FillMemory(&self->touchedObject, 0, 0x20);
        case PLAYER_SUBSTATE_LEAP_TO_HOOK:
        case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
            ((Attachment*)self->selfPoseSource)->mode0 = -1;
            self->desc02()->m2B(self);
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
            AT(Vec4, PS(void*, 0x2490), 0x300) = g_zeroVector;
            break;
        case PLAYER_SUBSTATE_KEY_COLLECTED:
            if (self->forcedOnOffObject != 0) {
                SetOnOffObjectForcedState((void*)self->forcedOnOffObject, 0);
                self->forcedOnOffObject = 0;
            }
            break;
        case PLAYER_SUBSTATE_ROLL: {
            BaseObject* o = (BaseObject*)self->slotObjects[4];
            if (o != 0) {
                o->desc->m03(o);
            }
            break;
        }
        }

        switch (sub) {
        case PLAYER_SUBSTATE_NONE:
            break;
        case PLAYER_SUBSTATE_JUMP: {
            Vec4 v;
            self->steerKeepsDirection = 0;
            self->canDoubleJump = 1;
            self->jumpStickPhase = 0;
            f32 now = g_gameTime[0];
            self->stickReleaseTime = now;
            self->stickFullTime = now;
            self->jumpStartTime = now;
            self->jumpSpeed = g_jumpSpeedBase * Fpu::Sqrt(self->gravityScale);
            self->groundContact = 0;
            StartSoundEffect(0x4F, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            ComputePlayerJumpVelocity(self, &v);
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
                ComputePolarOffset((Vec3*)&v, self->heading, 100.0f, v.z);
                self->jumpStickPhase = 3;
            } else {
                ComputePolarOffset((Vec3*)&v, self->stickHeading, self->jumpSpeed * self->stickLevel, v.z);
            }
            self->desc02()->m20(self, &v);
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
            ((Attachment*)self->selfPoseSource)->mode0 = 4;
            self->desc02()->m2B(self);
            if (self->state == PLAYER_STATE_AIR) {
                skip = 1;
            } else {
                anim = PS(void*, 0x1020);
            }
            InitContactPairFlags(((Collider*)self->heldObject)->world, (Collider*)self->heldObject);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        case 9: {
            ((Attachment*)self->selfPoseSource)->mode0 = 4;
            self->desc02()->m2B(self);
            if (self->state == PLAYER_STATE_AIR) {
                skip = 1;
            } else {
                anim = PS(void*, 0x1020);
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            Collider* c = (Collider*)((TargetFindingPoint*)self->leapTarget)->target;
            anim = PS(void*, 0x1030);
            if (c != 0) {
                c->partMode = 3;
            }
            break;
        }
        case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
        case PLAYER_SUBSTATE_LEAP_TO_RAIL: {
            Vec4 v;
            ComputeUpwardBoostVelocity(self, &v);
            self->desc02()->m20(self, &v);
            ((Attachment*)self->selfPoseSource)->mode0 = 4;
            self->desc02()->m2B(self);
            anim = PS(void*, 0x1030);
            self->canDoubleJump = 0;
            AsVec_175170(self->headingVelocity) = Vu0::Vec::Zero();
            StartSoundEffect(0x50, 0, 0, 0, 3000.0f, 300.0f, D_00263994, D_00263998, 0.0f, 0, 0);
            break;
        }
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
        case PLAYER_SUBSTATE_LEAP_TO_HOOK:
        case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
            skip = 1;
            ((Attachment*)self->selfPoseSource)->mode0 = 4;
            self->desc02()->m2B(self);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->canDoubleJump = 0;
            if (sub == PLAYER_SUBSTATE_LEAP_TO_CURVE || sub == PLAYER_SUBSTATE_LEAP_TO_POINT) {
                StartSoundEffect(0x94, 0, 0, &self->v140, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
            }
            break;
        case PLAYER_SUBSTATE_BARREL_EXIT: {
            Vec4 v;
            anim = PS(void*, 0xE2C);
            Vu0::Q(v) = Vu0::Add(Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::Scalar(Fpu::Sqrt(self->gravityScale) * 800.0f)), Vu0::Q(self->v150));
            self->desc02()->m20(self, &v);
            self->canDoubleJump = 1;
            break;
        }
        case PLAYER_SUBSTATE_LAUNCHED:
            self->canDoubleJump = 1;
            self->steerKeepsDirection = 1;
            self->jumpStickPhase = 2;
            self->jumpSpeed = g_jumpSpeedBase * Fpu::Sqrt(self->gravityScale);
            self->v2290 = self->v150;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->groundContact = 0;
            anim = PS(void*, 0x1020);
            self->v2290.z = 0.0f;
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
                self->heading = ArctangentOfRatio(self->v150.y, self->v150.x);
                TurnColliderTowardHeading(self);
            }
            ((Attachment*)self->selfPoseSource)->mode0 = 4;
            self->desc02()->m2B(self);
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
            self->caneModeEndTime = g_gameTime[0] + g_jumpAttackStrikeDuration;
            break;
        case PLAYER_SUBSTATE_DIVE_COLLECTION:
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->steerKeepsDirection = 1;
            self->foundNodeCount = 0;
            anim = self->markerAnim;
            break;
        case PLAYER_SUBSTATE_DOUBLE_JUMP: {
            Vec4 v;
            self->canDoubleJump = 0;
            anim = PS(void*, 0x1034);
            ComputeUpwardBoostVelocityUnitSlope(self, &v);
            self->desc02()->m20(self, &v);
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
                if (((Rail*)self->targetTrack)->slides != 0 && self->pathLeanBlend != 0) {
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
                        TargetCurve* o = (TargetCurve*)self->targetCurve;
                        if (o->f4C == 0) {
                            self->forcedOnOffObject = 0;
                        } else if (o->target != 0) {
                            self->forcedOnOffObject = (s32)o->target;
                        } else {
                            self->forcedOnOffObject = (s32)self->ownOnOffObject;
                            ResetPlayerOnOffObject(self);
                            OnOffObject* p = (OnOffObject*)self->forcedOnOffObject;
                            p->desc->m15(p, ((BaseObject*)self->targetCurve)->parent);
                            ((OnOffObject*)self->forcedOnOffObject)->obj = (OnOffCurve*)((PathCurveObject*)self->targetCurve)->curve;
                        }
                    } else if (self->targetPoint != 0) {
                        TargetPoint* o = (TargetPoint*)self->targetPoint;
                        if (o->f68 == 0) {
                            self->forcedOnOffObject = 0;
                        } else if (o->target != 0) {
                            self->forcedOnOffObject = (s32)o->target;
                        } else {
                            self->forcedOnOffObject = (s32)self->ownOnOffObject;
                            ResetPlayerOnOffObject(self);
                            OnOffObject* p = (OnOffObject*)self->forcedOnOffObject;
                            p->desc->m15(p, ((BaseObject*)self->targetPoint)->parent);
                            ((OnOffObject*)self->forcedOnOffObject)->orbitsPoint = 1;
                            ((OnOffObject*)self->forcedOnOffObject)->v400 = *(Vec4*)&((TargetPoint*)self->targetPoint)->pos;
                            ((OnOffObject*)self->forcedOnOffObject)->orbitRadius = ((TargetPoint*)self->targetPoint)->radius5C;
                        }
                    }
                    if ((OnOffObject*)self->forcedOnOffObject == self->ownOnOffObject) {
                        const Vec4* z = &g_zeroVector;
                        OnOffObject* p = (OnOffObject*)self->forcedOnOffObject;
                        p->desc02()->m1D(p, (Vec4*)z);
                        p = (OnOffObject*)self->forcedOnOffObject;
                        p->desc02()->m1E(p, (Mat3*)&g_identityMatrix);
                        p = (OnOffObject*)self->forcedOnOffObject;
                        p->desc02()->m20(p, (Vec4*)z);
                        p = (OnOffObject*)self->forcedOnOffObject;
                        p->desc02()->m21(p, (Vec4*)z);
                    }
                    if (self->forcedOnOffObject != 0) {
                        ((OnOffObject*)self->forcedOnOffObject)->switchedCollider = self;
                        SetOnOffObjectForcedState((void*)self->forcedOnOffObject, 1);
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
            anim = self->f1064;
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
            if (sub == PLAYER_SUBSTATE_KEY_COLLECTED && PS(void*, 0x267C) != 0) {
                self->forcedOnOffObject = PS(s32, 0x267C);
                SetOnOffObjectForcedState(PS(void*, 0x267C), 1);
            }
            if (sub == PLAYER_SUBSTATE_KEY_UNLOCK) {
                self->desc05()->m4F(self, 3);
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
            if (PS(void*, 0x25CC) != 0) {
                anim = PS(void*, 0x25CC);
            }
            PushCameraController(g_camera, 6, (CameraController*)((u8*)g_camera + 0x460), self, 0);
            break;
        case PLAYER_SUBSTATE_BINOCUCOM_LOOK: {
            f32 dim = 0.6f;
            SetVolumeChannelFactor(5, 0, dim);
            SetVolumeChannelFactor(5, 1, dim);
            StartCameraSounds((CameraSoundOwner*)((u8*)g_camera + 0x460));
            RequestCameraSnap(g_camera, 0);
            ((CaptionBox_175170_eu*)&g_typedTextCaptionBox)->child = self->pendingCaption;
            self->pendingCaption = 0;
            PushStackElement(&g_elementStack, &g_typedTextCaptionBox);
            break;
        }
        case PLAYER_SUBSTATE_BINOCUCOM_LOWER:
            if (PS(void*, 0x25D0) != 0) {
                anim = PS(void*, 0x25D0);
            }
            RemoveCameraControllers(g_camera, 0xF, 6, (CameraController*)((u8*)g_camera + 0x460), self, 0);
            RequestCameraSnap(g_camera, 0);
            break;
        case PLAYER_SUBSTATE_WATER_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_KNOCKED:
        case PLAYER_SUBSTATE_DEATH_COLLAPSE:
        case PLAYER_SUBSTATE_DEATH_DROWN:
            if (sub == PLAYER_SUBSTATE_DEATH_KNOCKED) {
                u128 vel = Vu0::Q(self->v150);
                if (-250.0f < Vu0::ToFloatMoved(Vu0::Dot(vel, Vu0::Q(self->headingMatrix.r[0])))) {
                    sub = 46;
                } else {
                    f32 len = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(vel, vel)));
                    f32 k = D_002639A0[0] + len * (D_002639A0[1] + len * D_002639A0[2]);
                    f32* range = (f32*)&g_unitRange;
                    f32 lo = range[0];
                    f32 hi = range[1];
                    f32 r;
                    if (k < lo) {
                        r = lo;
                    } else if (hi < k) {
                        r = hi;
                    } else {
                        r = k;
                    }
                    self->heading = WrapAngle(self->heading + WrapAngle(ArctangentOfRatio(self->v150.y, self->v150.x) + 3.14159274f - self->heading) * r);
                    TurnColliderTowardHeading(self);
                }
            }
            anim = self->subStateAnims[sub];
            if (sub == PLAYER_SUBSTATE_DEATH_DROWN || sub == PLAYER_SUBSTATE_WATER_SURVIVE) {
                if (PS(void*, 0x2490) != 0) {
                    AT(Vec4, PS(void*, 0x2490), 0x300) = *(Vec4*)D_00263980;
                }
            }
            if (sub == PLAYER_SUBSTATE_DEATH_DROWN) {
                Vec4 d;
                Vu0::Q(d) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(self->v140));
                self->heading = ArctangentOfRatio(d.y, d.x);
            }
            break;
        case PLAYER_SUBSTATE_PIT_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_PIT: {
            Vec4 d;
            Vu0::Q(d) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(self->v140));
            self->heading = ArctangentOfRatio(d.y, d.x);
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
            self->desc02()->m21(self, (Vec4*)&g_zeroVector);
            self->heading = self->stickHeading = ArctangentOfRatio(self->m110.r[0].y, self->m110.r[0].x);
            anim = self->subStateAnims[sub];
            break;
        case PLAYER_SUBSTATE_HURT_SHOCKED:
        case PLAYER_SUBSTATE_HURT_BURNED:
            flag = 0;
            self->heading = self->stickHeading = ArctangentOfRatio(self->m110.r[0].y, self->m110.r[0].x);
            anim = self->subStateAnims[sub];
            if (D_002639B8 != 0) {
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
            Vec4 v;
            u128 vel = Vu0::Q(self->v150);
            f32 most = D_00262E2C;
            Vu0::Q(v) = vel;
            s32 slow = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(vel, vel))) < D_002639B0[0];
            if (slow) {
                ComputePolarOffset((Vec3*)&v, self->heading, most, 0.0f);
            } else {
                f32 len = Vu0::ToFloatMoved(Vu0::Length(vel));
                if (len < most) {
                    Vu0::Q(v) = Vu0::MulX(vel, Vu0::Scalar(most / len));
                }
            }
            self->desc02()->m20(self, &v);
            v.z = 0.0f;
            Vu0::Vec len = NormalizeInPlace_175170(v, g_zeroVector);
            f32 k = Vu0::ToFloatMoved(len) / self->radius3CC;
            Vec4 spin;
            Vu0::Q(spin) = Vu0::FromFloats(-k * v.y, k * v.x, 0.0f);
            self->desc02()->m21(self, &spin);
            anim = PS(void*, 0x25D4);
            if (self->slotObjects[4] != 0) {
                if (GetUsableVaultRewards() & VAULT_REWARD_ELECTRIC_ROLL) {
                    BaseObject* o = (BaseObject*)self->slotObjects[4];
                    o->desc->m02(o);
                }
            }
            break;
        }
        case PLAYER_SUBSTATE_ROLL_AIRBORNE:
        case PLAYER_SUBSTATE_ROLL_END:
            anim = PS(void*, 0x25D4);
            break;
        case PLAYER_SUBSTATE_MINE_DROP:
            anim = PS(void*, 0x2760);
            break;
        case PLAYER_SUBSTATE_MINE_DETONATE:
            anim = PS(void*, 0x2764);
            break;
        }
    }

    if (state != self->state) {
        self->state = state;
        self->stateStartTime = g_gameTime[0];
    }
    if (sub != self->subState) {
        self->subState = sub;
        self->subStateStartTime = g_gameTime[0];
    }
    SelectPlayerStateAnimation(self);
    SetPlayerPartLayers(self, layers);
    if (sound != -1) {
        StartSoundEffect(sound, 0, 0, &self->v140, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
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
