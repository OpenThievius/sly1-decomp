// SPDX-License-Identifier: CC0-1.0
// PAL: the walkers all get the first target only when the level record holds no more than the
// host has and a flag only PAL has is clear (D_eu_0027F3A4); US tests the first alone.
// The player's words by offset, as player.cpp wrote them before its fields were named.
#define PS(T, o) (*(T*)((u8*)self + (o)))
extern s32 D_eu_0027F3A4;
void HandlePlayerNotification(Player* self, s32 kind, PlayerNotification* msg)
{
    HandleSwitchedColliderNotification(self, kind, msg);
    switch (kind) {
    // An animation player ended: queue the state that follows the finished clip.
    case 5:
        if ((void*)msg == PS(void*, 0x2244)) {
            self->pendingFlags |= 2;
            if (self->caneMode == PLAYER_CANE_MODE_CLIMB_GRAB) {
                self->pendingCaneMode = PLAYER_CANE_MODE_CLIMB;
            } else {
                self->pendingCaneMode = PLAYER_CANE_MODE_NONE;
            }
        } else if ((void*)msg == self->stateAnimPlayer) {
            switch (self->state) {
            case PLAYER_STATE_CLIMB:
                if (self->subState == PLAYER_SUBSTATE_CLIMB_TURN || self->subState == PLAYER_SUBSTATE_CLIMB_GRAB) {
                    self->pendingState = 7;
                    self->pendingSubState = 0x18;
                    self->pendingFlags |= 1;
                }
                break;
            case PLAYER_STATE_AIR:
                if (self->subState != PLAYER_SUBSTATE_JUMP_ATTACK) {
                    if (self->subState != PLAYER_SUBSTATE_DIVE_COLLECTION) {
                        break;
                    }
                }
                self->pendingState = 2;
                self->pendingSubState = 2;
                self->pendingFlags |= 1;
                break;
            case PLAYER_STATE_BINOCUCOM:
                if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_RAISE) {
                    self->pendingState = 0xC;
                    self->pendingSubState = 0x22;
                    self->pendingFlags |= 1;
                    break;
                }
                if (self->subState != PLAYER_SUBSTATE_BINOCUCOM_LOWER) {
                    break;
                }
            case PLAYER_STATE_KEY_SCENE:
            case PLAYER_STATE_DIVE:
            case PLAYER_STATE_DECOY:
            case PLAYER_STATE_STUN:
            case PLAYER_STATE_MINE:
                self->pendingSubState = -1;
                self->pendingState = 0;
                self->pendingFlags |= 1;
                break;
            case PLAYER_STATE_HURT:
                self->pendingFlags |= 0x10;
                break;
            }
        }
        break;
    // Kind 7 from the state clip [inference: it looped]: the eight-way blend picks its half again.
    case 7:
        if ((void*)msg == self->stateAnimPlayer) {
            switch (self->state) {
            case PLAYER_STATE_WALK_EIGHT_WAY:
            case PLAYER_STATE_CONTEXT:
                self->eightWayHalf = -1;
                break;
            }
        }
        break;
    // An animation marker of one of Sly's clips.
    case 0x13: {
        PlayerNoticePlayer* animPlayer = (PlayerNoticePlayer*)msg->source;
        if (animPlayer != (void*)self->stateAnimPlayer && animPlayer != (void*)self->caneAnimPlayer) {
            void* walker = self->stateWalker;
            if (walker == 0 || animPlayer != (void*)((StateWalker*)walker)->player) {
                break;
            }
        }
        switch (msg->code) {
        // Root motion: set the velocity from the clip's moved track.
        case 0x138: {
            Vec4 velocity;
            AnimationTrack* track = animPlayer->anim->movedTrack;
            if (track == 0) {
                break;
            }
            PositionCurve* curve = track->pos;
            curve->vt->eval(curve, self, animPlayer->time, animPlayer->speed, 0, 0, &velocity);
            Vu0::Q(velocity) = Vu0::Rotate(self->headingMatrix, Vu0::Q(velocity));
            self->desc02()->setVelocity(self, &velocity);
            if (animPlayer == (void*)self->stateAnimPlayer) {
                Vec4 negOneVec;
                u128 negOne = Vu0::FromFloat(-1.0f);
                Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(velocity), negOne);
                Vu0::Q(negOneVec) = negOne;
            }
            break;
        }
        case 0x13C:
            if (self->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
                self->spinTargetRate = (f32)g_spinTargetRateSubState8;
            } else {
                self->spinTargetRate = (f32)g_spinTargetRateDefault;
            }
            break;
        case 0x13D:
            self->spinTargetRate = 0;
            break;
        case 0x13A:
            self->holdFocus = 1;
            break;
        case 0x13B:
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(self->pos));
            self->holdFocus = 0;
            self->poseOffset.z = 0.0f;
            break;
        // Key scene: send an effect (0x1A) from Sly to each key collected so far.
        case 0x13E: {
            f32 left = GetAnimationMarkerTime(((PlayerNoticePlayer*)self->stateAnimPlayer)->anim, 0x140) - msg->time;
            self->data.effectCount = 0;
            s32 most = g_currentEpisode->keysFound;
            s32 count = ((WalkerHost*)self->walkerHost)->count;
            s32 keyCount = MinOfCounts(count, most);
            for (s32 i = 0; i < keyCount; i++) {
                WalkerHost* host = ((WalkerHost*)self->walkerHost)->list[i];
                Effect* fx = CreateEffect(0x1A, 0);
                self->data.effects[self->data.effectCount++] = fx;
                if (fx != 0) {
                    f32 nearest = 300.0f;
                    fx->vt->init(fx, (u8*)&self->data.trailSources[0]->worldPos, g_keyEffectScale, 0);
                    AddEffectListener(fx, self);
                    PlacedObject* to = (PlacedObject*)host->keyTarget;
                    f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(to->worldPos), Vu0::Q(self->data.trailSources[0]->worldPos))));
                    fx->object = to;
                    distance = nearest >? distance;
                    fx->life = left <? (distance * 0.00055555557f);
                    fx->acceleration = g_currentWorld->gravity;
                    fx->source = self->data.trailSources[0];
                }
            }
            break;
        }
        // Key scene: the keys open their locks (all found, or not yet), and effects fly back.
        case 0x140: {
            s32 i;
            s32 all = !(g_currentEpisode->keysFound < ((WalkerHost*)self->walkerHost)->count) && D_eu_0027F3A4 == 0;
            for (i = 0; i < ((WalkerHost*)self->walkerHost)->count; i++) {
                WalkerHost* host = ((WalkerHost*)self->walkerHost)->list[i];
                if (i < g_currentEpisode->keysFound) {
                    if (all) {
                        SetStateWalkerTarget((StateWalker*)host->walker, 0x22F);
                    } else {
                        SetStateWalkerTarget((StateWalker*)host->walker, 0x230);
                    }
                } else {
                    SetStateWalkerTarget((StateWalker*)host->walker, 0x231);
                }
            }
            if (all) {
                SetStateWalkerTarget((StateWalker*)(((WalkerHost*)self->walkerHost)->groupWalker), 0x22F);
                g_currentEpisode->flags |= ((WalkerHost*)self->walkerHost)->levelFlag;
            } else {
                SetStateWalkerTarget((StateWalker*)(((WalkerHost*)self->walkerHost)->groupWalker), 0x230);
            }
            f32* marker = (f32*)FindAnimationMarkerEvent(((PlayerNoticePlayer*)self->stateAnimPlayer)->anim, 0x13F);
            if (marker == 0) {
                break;
            }
            f32 left = marker[0] - ((PlayerNoticePlayer*)self->stateAnimPlayer)->time;
            self->data.effectCount = 0;
            s32 most = g_currentEpisode->keysFound;
            s32 count = ((WalkerHost*)self->walkerHost)->count;
            s32 keyCount = MinOfCounts(count, most);
            for (i = 0; i < keyCount; i++) {
                WalkerHost* host = ((WalkerHost*)self->walkerHost)->list[i];
                Effect* fx = CreateEffect(0x1A, 0);
                self->data.effects[self->data.effectCount++] = fx;
                if (fx != 0) {
                    f32 nearest = 300.0f;
                    fx->vt->init(fx, (u8*)&((PlacedObject*)host->keyTarget)->worldPos, 1.0f / g_keyEffectScale, 0);
                    AddEffectListener(fx, self);
                    f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(((PlacedObject*)host->keyTarget)->worldPos), Vu0::Q(self->data.trailSources[0]->worldPos))));
                    fx->object = self->data.trailSources[0];
                    distance = nearest >? distance;
                    f32 life = left <? (distance * 0.0016666667f);
                    fx->life = life;
                    fx->acceleration = g_currentWorld->gravity;
                    fx->source = host->keyTarget;
                    fx->start = g_gameClock.time + (left - life);
                }
            }
            break;
        }
        case 0x15E:
            PS(s32, 0x2738) = 1;
            break;
        case 0x15F:
            PS(s32, 0x2738) = 0;
            break;
        case 0x144:
            self->pendingFlags |= 0x10;
            break;
        case 0x143:
            self->nextAttackAllowed = 1;
            break;
        }
        break;
    }
    // Entered or left a containing collider.
    case 0xA:
        if (msg->obj == self) {
            self->containingCollider = (Collider*)msg->source;
            for (u32 slot = 0; slot < 8; slot++) {
                self->hitStamps[slot].time = 0;
            }
        }
        break;
    case 0xB:
        if (msg->obj == self && msg->source == self->containingCollider) {
            self->containingCollider = 0;
        }
        break;
    // The object Sly holds (hook, path, spire or rail) goes away: drop him.
    case 2: {
        void* held;
        switch (self->state) {
        case PLAYER_STATE_SWING:
            held = self->boundObject;
            goto check;
        case PLAYER_STATE_CLIMB:
            held = self->aimCurve;
            goto check;
        case PLAYER_STATE_CONTEXT:
            if (self->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
                goto pushed;
            }
            if (self->contextMode != PLAYER_CONTEXT_MODE_SPIRE) {
                break;
            }
            held = PS(void*, 0x23B8);
        check:
            if (held == (void*)msg) {
                DropPlayerFromHold(self);
            }
            break;
        pushed:
            if (self->targetTrack == (void*)msg) {
                DropPlayerFromHold(self);
            }
            break;
        }
        break;
    }
    }
}
#undef PS
