// SPDX-License-Identifier: CC0-1.0
// PAL: at the key-open marker the keys and the lock get KEY_WALKER_OPEN_ALL only when every key is
// found and a flag only PAL has is clear (D_eu_0027F3A4); US tests the keys alone.
extern s32 D_eu_0027F3A4;
void HandlePlayerNotification(Player* self, s32 kind, PlayerNotification* msg)
{
    HandleSwitchedColliderNotification(self, kind, msg);
    switch (kind) {
    // An animation player ended: queue the state that follows the finished clip.
    case OBJECT_NOTIFY_ANIMATION_ENDED:
        if ((void*)msg == self->caneAnimPlayer) {
            self->pendingFlags |= PLAYER_PENDING_CANE_MODE;
            if (self->caneMode == PLAYER_CANE_MODE_CLIMB_GRAB) {
                self->pendingCaneMode = PLAYER_CANE_MODE_CLIMB;
            } else {
                self->pendingCaneMode = PLAYER_CANE_MODE_NONE;
            }
        } else if ((void*)msg == self->stateAnimPlayer) {
            switch (self->state) {
            case PLAYER_STATE_CLIMB:
                if (self->subState == PLAYER_SUBSTATE_CLIMB_TURN || self->subState == PLAYER_SUBSTATE_CLIMB_GRAB) {
                    self->pendingState = PLAYER_STATE_CLIMB;
                    self->pendingSubState = PLAYER_SUBSTATE_CLIMB_IDLE;
                    self->pendingFlags |= PLAYER_PENDING_STATE;
                }
                break;
            case PLAYER_STATE_AIR:
                if (self->subState != PLAYER_SUBSTATE_JUMP_ATTACK) {
                    if (self->subState != PLAYER_SUBSTATE_DIVE_COLLECTION) {
                        break;
                    }
                }
                self->pendingState = PLAYER_STATE_AIR;
                self->pendingSubState = PLAYER_SUBSTATE_FALL;
                self->pendingFlags |= PLAYER_PENDING_STATE;
                break;
            case PLAYER_STATE_BINOCUCOM:
                if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_RAISE) {
                    self->pendingState = PLAYER_STATE_BINOCUCOM;
                    self->pendingSubState = PLAYER_SUBSTATE_BINOCUCOM_LOOK;
                    self->pendingFlags |= PLAYER_PENDING_STATE;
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
                self->pendingSubState = PLAYER_SUBSTATE_NONE;
                self->pendingState = PLAYER_STATE_STAND;
                self->pendingFlags |= PLAYER_PENDING_STATE;
                break;
            case PLAYER_STATE_HURT:
                self->pendingFlags |= PLAYER_PENDING_CALLBACK;
                break;
            }
        }
        break;
    // Kind 7 from the state clip [inference: it looped]: the eight-way blend picks its half again.
    case OBJECT_NOTIFY_ANIMATION_LOOPED:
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
    case OBJECT_NOTIFY_ANIMATION_MARKER: {
        PlayerNoticePlayer* animPlayer = (PlayerNoticePlayer*)msg->source;
        if (animPlayer != (void*)self->stateAnimPlayer && animPlayer != (void*)self->caneAnimPlayer) {
            void* walker = self->stateWalker;
            if (walker == 0 || animPlayer != (void*)((StateWalker*)walker)->player) {
                break;
            }
        }
        switch (msg->code) {
        // Root motion: set the velocity from the clip's moved track.
        case PLAYER_MARKER_ROOT_MOTION: {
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
        case PLAYER_MARKER_SPIN_START:
            if (self->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
                self->spinTargetRate = (f32)g_spinTargetRateSubState8;
            } else {
                self->spinTargetRate = (f32)g_spinTargetRateDefault;
            }
            break;
        case PLAYER_MARKER_SPIN_STOP:
            self->spinTargetRate = 0;
            break;
        case PLAYER_MARKER_HOLD_FOCUS:
            self->holdFocus = 1;
            break;
        case PLAYER_MARKER_RELEASE_FOCUS:
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(self->pos));
            self->holdFocus = 0;
            self->poseOffset.z = 0.0f;
            break;
        // Key scene: send an effect (0x1A) from Sly to each key collected so far.
        case PLAYER_MARKER_KEYS_FLY_OUT: {
            f32 timeLeft = GetAnimationMarkerTime(((PlayerNoticePlayer*)self->stateAnimPlayer)->anim, PLAYER_MARKER_KEYS_OPEN) - msg->time;
            self->data.effectCount = 0;
            s32 most = g_currentEpisode->keysFound;
            s32 count = ((WalkerHost*)self->walkerHost)->count;
            s32 keyCount = MinOfCounts(count, most);
            for (s32 i = 0; i < keyCount; i++) {
                WalkerHost* host = ((WalkerHost*)self->walkerHost)->list[i];
                Effect* keyEffect = CreateEffect(KEY_EFFECT_KIND, 0);
                self->data.effects[self->data.effectCount++] = keyEffect;
                if (keyEffect != 0) {
                    f32 nearest = KEY_EFFECT_MIN_DISTANCE;
                    keyEffect->vt->init(keyEffect, (u8*)&self->data.trailSources[0]->worldPos, g_keyEffectScale, 0);
                    AddEffectListener(keyEffect, self);
                    PlacedObject* key = (PlacedObject*)host->keyTarget;
                    f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(key->worldPos), Vu0::Q(self->data.trailSources[0]->worldPos))));
                    keyEffect->object = key;
                    distance = nearest >? distance;
                    keyEffect->life = timeLeft <? (distance * (1.0f / KEY_EFFECT_OUT_SPEED));
                    keyEffect->acceleration = g_currentWorld->gravity;
                    keyEffect->source = self->data.trailSources[0];
                }
            }
            break;
        }
        // Key scene: the keys open their locks (all found, or not yet), and effects fly back.
        case PLAYER_MARKER_KEYS_OPEN: {
            s32 i;
            s32 all = !(g_currentEpisode->keysFound < ((WalkerHost*)self->walkerHost)->count) && D_eu_0027F3A4 == 0;
            for (i = 0; i < ((WalkerHost*)self->walkerHost)->count; i++) {
                WalkerHost* host = ((WalkerHost*)self->walkerHost)->list[i];
                if (i < g_currentEpisode->keysFound) {
                    if (all) {
                        SetStateWalkerTarget((StateWalker*)host->walker, KEY_WALKER_OPEN_ALL);
                    } else {
                        SetStateWalkerTarget((StateWalker*)host->walker, KEY_WALKER_OPEN_SOME);
                    }
                } else {
                    SetStateWalkerTarget((StateWalker*)host->walker, KEY_WALKER_MISSING);
                }
            }
            if (all) {
                SetStateWalkerTarget((StateWalker*)(((WalkerHost*)self->walkerHost)->groupWalker), KEY_WALKER_OPEN_ALL);
                g_currentEpisode->flags |= ((WalkerHost*)self->walkerHost)->levelFlag;
            } else {
                SetStateWalkerTarget((StateWalker*)(((WalkerHost*)self->walkerHost)->groupWalker), KEY_WALKER_OPEN_SOME);
            }
            f32* marker = (f32*)FindAnimationMarkerEvent(((PlayerNoticePlayer*)self->stateAnimPlayer)->anim, PLAYER_MARKER_KEYS_RETURN_END);
            if (marker == 0) {
                break;
            }
            f32 timeLeft = marker[0] - ((PlayerNoticePlayer*)self->stateAnimPlayer)->time;
            self->data.effectCount = 0;
            s32 most = g_currentEpisode->keysFound;
            s32 count = ((WalkerHost*)self->walkerHost)->count;
            s32 keyCount = MinOfCounts(count, most);
            for (i = 0; i < keyCount; i++) {
                WalkerHost* host = ((WalkerHost*)self->walkerHost)->list[i];
                Effect* keyEffect = CreateEffect(KEY_EFFECT_KIND, 0);
                self->data.effects[self->data.effectCount++] = keyEffect;
                if (keyEffect != 0) {
                    f32 nearest = KEY_EFFECT_MIN_DISTANCE;
                    keyEffect->vt->init(keyEffect, (u8*)&((PlacedObject*)host->keyTarget)->worldPos, 1.0f / g_keyEffectScale, 0);
                    AddEffectListener(keyEffect, self);
                    f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(((PlacedObject*)host->keyTarget)->worldPos), Vu0::Q(self->data.trailSources[0]->worldPos))));
                    keyEffect->object = self->data.trailSources[0];
                    distance = nearest >? distance;
                    f32 life = timeLeft <? (distance * (1.0f / KEY_EFFECT_BACK_SPEED));
                    keyEffect->life = life;
                    keyEffect->acceleration = g_currentWorld->gravity;
                    keyEffect->source = host->keyTarget;
                    keyEffect->start = g_gameClock.time + (timeLeft - life);
                }
            }
            break;
        }
        case PLAYER_MARKER_PRESS_ARM:
            self->pressArmed = 1;
            break;
        case PLAYER_MARKER_PRESS_DISARM:
            self->pressArmed = 0;
            break;
        case PLAYER_MARKER_CALLBACK:
            self->pendingFlags |= PLAYER_PENDING_CALLBACK;
            break;
        case PLAYER_MARKER_NEXT_ATTACK:
            self->nextAttackAllowed = 1;
            break;
        }
        break;
    }
    // Entered or timeLeft a containing collider.
    case OBJECT_NOTIFY_CONTACT_BEGAN:
        if (msg->obj == self) {
            self->containingCollider = (Collider*)msg->source;
            for (u32 slot = 0; slot < 8; slot++) {
                self->hitStamps[slot].time = 0;
            }
        }
        break;
    case OBJECT_NOTIFY_CONTACT_ENDED:
        if (msg->obj == self && msg->source == self->containingCollider) {
            self->containingCollider = 0;
        }
        break;
    // The object Sly holds (hook, path, spire or rail) goes away: drop him.
    case OBJECT_NOTIFY_DETACHED: {
        void* held;
        // Written with gotos: retail tests the rail's track in a block of its own after the shared
        // test of the others; returns or a structured switch reorder the blocks.
        switch (self->state) {
        case PLAYER_STATE_SWING:
            held = self->boundObject;
            goto drop_if_held;
        case PLAYER_STATE_CLIMB:
            held = self->aimCurve;
            goto drop_if_held;
        case PLAYER_STATE_CONTEXT:
            if (self->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
                goto drop_if_on_track;
            }
            if (self->contextMode != PLAYER_CONTEXT_MODE_SPIRE) {
                break;
            }
            held = self->targetNode;
        drop_if_held:
            if (held == (void*)msg) {
                DropPlayerFromHold(self);
            }
            break;
        drop_if_on_track:
            if (self->targetTrack == (void*)msg) {
                DropPlayerFromHold(self);
            }
            break;
        }
        break;
    }
    }
}
