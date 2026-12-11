// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
// PAL: the Binocucom screen's state and sequence sit at 0x570 and 0x5B0 (not 0x260 and 0x324).
struct BinocucomScreen_eu {
    u8 pad000[0x570];
    s32 state;              // 0x570
    u8 pad574[0x5B0 - 0x574];
    void* sequence;         // 0x5B0
};

void ControlPlayer(Player* self, PadRecord* pad, f32 dt)
{
    // A stick push or a face button lets go of anything the animation carries; otherwise the
    // frame is ignored.
    if (HasAnimationDrivenAttachment(self)) {
        if (!(0.0f < pad->stickMagnitude) && (pad->flags & (PAD_BUTTON_TRIANGLE | PAD_BUTTON_CIRCLE | PAD_BUTTON_CROSS | PAD_BUTTON_SQUARE)) == 0) {
            return;
        }
        ReleaseAnimationDrivenAttachments(self);
    }
    PadRecord blank;
    // Control blocked (a triggered sequence waits to show, or an activation is queued): cancel the
    // states that need the pad and read a cleared pad record instead.
    if (g_waitingSequenceCount > 0 || self->walkerActivation != 0 || self->firstActivation != 0 || self->secondActivation != 0) {
        switch (self->state) {
        case PLAYER_STATE_BINOCUCOM:
            if (self->pendingCaption == 0) {
                SetPlayerState(g_player, PLAYER_STATE_BINOCUCOM, PLAYER_SUBSTATE_BINOCUCOM_LOWER);
            }
            break;
        case PLAYER_STATE_LEDGE_HANG:
            if (g_gameClock.time - self->stateStartTime > 0.2f) {
                self->jumpKind = PLAYER_JUMP_KIND_FROM_LEDGE;
                SetPlayerState(g_player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_JUMP);
            }
            break;
        case PLAYER_STATE_AIR:
            switch (self->subState) {
            case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
            case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
            case PLAYER_SUBSTATE_LEAP_TO_RAIL:
            case PLAYER_SUBSTATE_LEAP_TO_CURVE:
            case PLAYER_SUBSTATE_LEAP_TO_POINT:
            case PLAYER_SUBSTATE_LEAP_TO_HOOK:
            case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
                SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
                break;
            }
            break;
        }
        FillMemory(&blank, 0, sizeof(blank));
        pad = &blank;
    }
    // While the entry queue walks Sly through a scripted entrance, the pad is cleared and the
    // queue drives him; Start (0x800) skips to the level the queue leads to.
    if (self->state != PLAYER_STATE_HURT) {
        if (self->entryQueue != 0 && IsEntryQueueRunning(self->entryQueue)) {
            EntryQueue* queue = self->entryQueue;
            if ((g_padRecord.flags & PAD_BUTTON_START) && g_screenFadeMode == SCREEN_FADE_MODE_IDLE) {
                s32 start = queue->entryIndex;
                if (start >= 0) {
                    for (s32 i = start; i < queue->entryCount; i++) {
                        QueueEntry* entry = &((QueueEntry*)queue->buffer)[i];
                        if (entry->kind == 1) {
                            BaseObject* object = FindFirstObjectById(queue->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, entry->id, (void*)queue->lastFoundObject);
                            if (object != 0 && IsObjectOfKind(object, CLASS_ARRIVAL_POINT)) {
                                StartLevelFade(&g_loadedLevelKey, object->id, SCREEN_FADE_STYLE_SLOW);
                                ClearPadPressedBits(&g_padRecord, PAD_BUTTON_START);
                                break;
                            }
                        }
                    }
                }
            }
            FillMemory(&blank, 0, sizeof(blank));
            pad = &blank;
            DrivePlayerFromEntryQueue(self->entryQueue, &blank);
        } else {
            if (self->entryQueue != 0) {
                UnbindEntryQueue(self->entryQueue);
            }
            ReadTurningColliderStickHeading(self, pad);
        }
    } else {
        ReadTurningColliderStickHeading(self, pad);
    }
    // Decide whether X (0x40) jumps from here: a floor just below, a hang, a swing or a context
    // move allow it; a press that cannot jump yet is remembered for 0.1 s (jump buffering).
    s32 toggleBinocucom = 0;
    s32 noFloor = 0;
    s32 moving;
    s32 falling = 0;
    s32 jump = 0;
    WrapAngle(self->stickHeading - ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x));
    if (pad->flags & PAD_BUTTON_CROSS) {
        switch (self->state) {
        case PLAYER_STATE_CONTEXT:
            if (self->contextMode == PLAYER_CONTEXT_MODE_BARREL || self->contextMode == PLAYER_CONTEXT_MODE_SPIRE || self->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
                jump = 1;
            }
            break;
        case PLAYER_STATE_AIR:
            switch (self->subState) {
            case PLAYER_SUBSTATE_JUMP_ATTACK:
            case PLAYER_SUBSTATE_DIVE_COLLECTION:
                break;
            default:
                if (self->canDoubleJump != 0) {
                    Vec4 probe;
                    Vu0::Q(probe) = Vu0::MulXSum3(Vu0::Q(g_unitZVector), Vu0::Scalar(-self->probeDepth),
                                                Vu0::Q(self->velocity), Vu0::Scalar(0.1f),
                                                Vu0::Q(self->gravity), Vu0::Scalar(0.5f * 0.1f * 0.1f));
                    falling = HasFloorAtPlayerOffset(self, &probe) == 0;
                }
                break;
            }
            break;
        case PLAYER_STATE_HURT:
            goto held; // hurt: no jump and no press remembered
        case PLAYER_STATE_WALK_EIGHT_WAY:
        default: {
            Vec4 probe;
            Vu0::Set(probe, Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-self->probeDepth - 60.0f)));
            if (g_gameClock.time - self->groundContactTime < 0.1f || HasFloorAtPlayerOffset(self, &probe)) {
                jump = 1;
            }
            break;
        }
        case PLAYER_STATE_SWING:
        case PLAYER_STATE_CLIMB:
        case PLAYER_STATE_LEDGE_HANG:
            jump = 1;
            break;
        }
        if (!jump) {
            self->jumpPressTime = g_gameClock.time;
        }
    } else if (g_gameClock.time - self->jumpPressTime < 0.1f && g_gameClock.time - self->groundContactTime < 0.1f) {
        jump = 1;
    }
held:
    switch (self->state) {
    case PLAYER_STATE_STAND:
    case PLAYER_STATE_RUN:
    case PLAYER_STATE_WALK_EIGHT_WAY:
    case PLAYER_STATE_CONTEXT:
    case PLAYER_STATE_DECOY:
    case PLAYER_STATE_STUN:
    case PLAYER_STATE_MINE:
        if (g_gameClock.time - self->groundContactTime > 0.1f) {
            Vec4 probe;
            if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_INVISIBLE) {
                Vu0::Q(probe) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-self->probeDepth - 200.0f));
            } else {
                Vu0::Q(probe) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-self->probeDepth - 60.0f));
            }
            noFloor = !HasFloorAtPlayerOffset(self, &probe);
        }
        break;
    default:
        noFloor = 0;
        break;
    }
    moving = 0.0f < self->stickLevel;
    s32 aim = pad->buttons & PAD_BUTTON_CIRCLE;
    s32 divePressed = 0;
    // Gather the other inputs: the stick, Circle held (0x20) and Triangle with the Dive power-up.
    if (pad->flags & PAD_BUTTON_TRIANGLE) {
        divePressed = g_selectedPowerUp == POWER_UP_DIVE;
    }
    UpdatePowerUps(self, pad);
    // The skip, the replay and the Binocucom toggle on L1/R1; see the US definition.
    if (!IsTopCameraController((CameraController*)&g_camera->baseController)) {
        PadRecord* routedPad = (g_padRouting & PAD_ROUTING_SCREENS) ? &g_padRecord : &g_blankPadRecord;
        StepSequence* seq = (StepSequence*)((BinocucomScreen_eu*)&g_binocucomScreen)->sequence;
        if (seq != 0 && seq->state == SEQUENCE_STATE_RUNNING && seq->buttonSkipBlocked == 0 && (routedPad->flags & (PAD_BUTTON_L1 | PAD_BUTTON_R1)) && *seq->playedSlot != 0) {
            if (self->state == PLAYER_STATE_BINOCUCOM) {
                self->pendingCaption = 0;
                toggleBinocucom = 1;
            }
            SkipRemainingSteps((StepSequence*)((BinocucomScreen_eu*)&g_binocucomScreen)->sequence);
            ClearPadPressedBits(routedPad, PAD_BUTTON_L1 | PAD_BUTTON_R1);
        } else if (self->binocucomBlocked != 0 || (pad->flags & (PAD_BUTTON_L1 | PAD_BUTTON_R1))) {
            if (self->state == PLAYER_STATE_BINOCUCOM) {
                if (((BinocucomScreen_eu*)&g_binocucomScreen)->sequence == 0) {
                    self->pendingCaption = 0;
                    toggleBinocucom = 1;
                }
            } else if (((BinocucomScreen_eu*)&g_binocucomScreen)->sequence == 0) {
                if ((pad->flags & PAD_BUTTON_L1) && g_replayPromptSequence != 0 && (self->binocucomBlocked == 0 || g_replayPromptSequence->mode == SEQUENCE_MODE_FRAMED_CAPTION)) {
                    SetStepSequenceState(g_replayPromptSequence, SEQUENCE_STATE_WAITING);
                } else if (self->binocucomBlocked == 0) {
                    self->pendingCaption = 0;
                    toggleBinocucom = 1;
                }
            }
        }
    }
    // Change state until the chosen state is the current one: each case maps the inputs
    // gathered above to the next state.
    for (;;) {
        s32 state = self->state;
        s32 sub = self->subState;
        s32 target;
        // Entering the new state: its state graph entry, part layers and set-up.
        switch (state) {
        // Hurt: the Lucky Charm lets X stamp a press that ends the hit early.
        case PLAYER_STATE_HURT:
            if (HasLuckyCharm()) {
                if (pad->flags & PAD_BUTTON_CROSS) {
                    ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
                    self->buttonPressTime = g_gameClock.time;
                }
            }
            if (self->pressArmed != 0 && g_gameClock.time - self->buttonPressTime < g_playerCallbackWindow[0]) {
                RunPlayerCallback(self);
                state = self->state;
                sub = self->subState;
            }
            break;
        // Stand: jump, fall, dive, a Circle target, the Binocucom, or run when the stick moves.
        case PLAYER_STATE_STAND:
            if ((self->caneMode == PLAYER_CANE_MODE_RECOIL_A || self->caneMode == PLAYER_CANE_MODE_RECOIL_B) && self->nextAttackAllowed == 0) {
                break;
            }
            if (jump) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_JUMP;
                break;
            }
            if (noFloor) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_FALL;
                break;
            }
            if (divePressed && (GetUsableVaultRewards() & VAULT_REWARD_DIVE)) {
                state = PLAYER_STATE_DIVE;
                sub = PLAYER_SUBSTATE_DIVE;
                break;
            }
            if (aim) {
                target = ChooseNearbyPlayerTarget(self, 0, &self->contextMode);
                if (target != PLAYER_SUBSTATE_NONE) {
                    state = PLAYER_STATE_CONTEXT;
                    sub = target;
                    break;
                }
                if (pad->flags & PAD_BUTTON_CIRCLE) {
                    StartSoundEffect(PLAYER_SOUND_CIRCLE_REFUSED, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_circleRefusedSoundVolume, 0.0f, 0.0f, 0, 0);
                }
            }
            if (toggleBinocucom) {
                state = PLAYER_STATE_BINOCUCOM;
                sub = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
                break;
            }
            if (moving) {
                state = PLAYER_STATE_RUN;
                sub = PLAYER_SUBSTATE_NONE;
            }
            break;
        // Run: as standing, back to standing when the stick is released.
        case PLAYER_STATE_RUN:
            if (jump) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_JUMP;
                self->jumpKind = PLAYER_JUMP_KIND_RUNNING;
                break;
            }
            if (noFloor) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_FALL;
                break;
            }
            if (divePressed && (GetUsableVaultRewards() & VAULT_REWARD_DIVE)) {
                state = PLAYER_STATE_DIVE;
                sub = PLAYER_SUBSTATE_DIVE;
                break;
            }
            if (aim) {
                target = ChooseNearbyPlayerTarget(self, 0, &self->contextMode);
                if (target != PLAYER_SUBSTATE_NONE) {
                    state = PLAYER_STATE_CONTEXT;
                    sub = target;
                    break;
                }
                if (pad->flags & PAD_BUTTON_CIRCLE) {
                    StartSoundEffect(PLAYER_SOUND_CIRCLE_REFUSED, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_circleRefusedSoundVolume, 0.0f, 0.0f, 0, 0);
                }
            }
            if (toggleBinocucom) {
                state = PLAYER_STATE_BINOCUCOM;
                sub = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
                break;
            }
            if (!moving) {
                state = PLAYER_STATE_STAND;
                sub = PLAYER_SUBSTATE_NONE;
            }
            break;
        // Eight-way walk: always returns to standing unless something else is chosen.
        case PLAYER_STATE_WALK_EIGHT_WAY:
            if (jump) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_JUMP;
                break;
            }
            if (noFloor) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_FALL;
                break;
            }
            if (aim) {
                target = ChooseNearbyPlayerTarget(self, 0, &self->contextMode);
                if (target != PLAYER_SUBSTATE_NONE) {
                    state = PLAYER_STATE_CONTEXT;
                    sub = target;
                    break;
                }
                if (pad->flags & PAD_BUTTON_CIRCLE) {
                    StartSoundEffect(PLAYER_SOUND_CIRCLE_REFUSED, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_circleRefusedSoundVolume, 0.0f, 0.0f, 0, 0);
                }
            }
            if (toggleBinocucom) {
                state = PLAYER_STATE_BINOCUCOM;
                sub = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
                break;
            }
            state = PLAYER_STATE_STAND;
            sub = PLAYER_SUBSTATE_NONE;
            break;
        // Air: once the move allows it, Circle picks a leap target, Square a jump attack, the
        // Dive key a dive collection; a fresh jump starts a double jump.
        case PLAYER_STATE_AIR: {
            s32 ready = !(sub == PLAYER_SUBSTATE_LEAP_TO_SPIRE || sub == PLAYER_SUBSTATE_LEAP_TO_RAIL || sub == PLAYER_SUBSTATE_LEAP_TO_POINT || sub == PLAYER_SUBSTATE_LEAP_TO_CURVE || sub == PLAYER_SUBSTATE_LEAP_TO_HOOK || sub == PLAYER_SUBSTATE_LEAP_TO_CLIMB || sub == PLAYER_SUBSTATE_DIVE_COLLECTION)
                && (sub != PLAYER_SUBSTATE_BARREL_EXIT || g_gameClock.time - self->subStateStartTime > 0.05f);
            if (ready) {
                if (pad->flags & PAD_BUTTON_CIRCLE) {
                    ClearPadPressedBits(pad, PAD_BUTTON_CIRCLE);
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                    sub = ChoosePlayerTargetByCost(self, 0);
                    break;
                }
                if ((sub != PLAYER_SUBSTATE_LAUNCHED || self->airSteerSpeed != 0.0f) && (pad->flags & PAD_BUTTON_SQUARE)) {
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                    sub = PLAYER_SUBSTATE_JUMP_ATTACK;
                    ClearPadPressedBits(pad, PAD_BUTTON_SQUARE);
                    break;
                }
            }
            if (ready && divePressed && (GetUsableVaultRewards() & VAULT_REWARD_DIVE_COLLECTION)) {
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                sub = PLAYER_SUBSTATE_DIVE_COLLECTION;
                break;
            }
            if (jump) {
                sub = PLAYER_SUBSTATE_JUMP;
                // The jump ends a Slow Motion Jump's slow unless Triangle is held or Sly has the
                // Perpetual Slow Motion page
                if (GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW) {
                    break;
                }
                if (!(pad->buttons & PAD_BUTTON_TRIANGLE)) {
                    self->slowMotionOn = 0;
                }
                break;
            }
            if (falling) {
                sub = PLAYER_SUBSTATE_DOUBLE_JUMP;
            }
            break;
        }
        // Swing or climb: X jumps off.
        case PLAYER_STATE_SWING:
        case PLAYER_STATE_CLIMB:
            if (jump) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_JUMP;
                self->jumpKind = PLAYER_JUMP_KIND_FROM_HOLD;
            }
            break;
        // Context move: X leaves the barrel, rail or spire; releasing Circle ends the move.
        case PLAYER_STATE_CONTEXT:
            if (self->contextMode == PLAYER_CONTEXT_MODE_BARREL) {
                if (jump) {
                    state = PLAYER_STATE_AIR;
                    sub = PLAYER_SUBSTATE_BARREL_EXIT;
                }
                break;
            }
            if (jump) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_JUMP;
                break;
            }
            if (self->contextMode == PLAYER_CONTEXT_MODE_RAIL || self->contextMode == PLAYER_CONTEXT_MODE_SPIRE) {
                break;
            }
            if (divePressed && (GetUsableVaultRewards() & VAULT_REWARD_DIVE)) {
                state = PLAYER_STATE_DIVE;
                sub = PLAYER_SUBSTATE_DIVE;
                break;
            }
            if (noFloor) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_FALL;
                break;
            }
            if (pad->buttons & PAD_BUTTON_CIRCLE) {
                break;
            }
            if (g_padSelectFlags & PAD_SELECT_MENU) {
                break;
            }
            state = ChoosePlayerNextState(self);
            sub = PLAYER_SUBSTATE_NONE;
            break;
        case PLAYER_STATE_LEDGE_HANG:
            if (jump) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_JUMP;
                self->jumpKind = PLAYER_JUMP_KIND_FROM_LEDGE;
            }
            break;
        // Binocucom: look once raised, lower when the caption ends or is skipped, then stand.
        case PLAYER_STATE_BINOCUCOM:
            if (toggleBinocucom) {
                if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
                    sub = PLAYER_SUBSTATE_BINOCUCOM_LOWER;
                    PopStackElement(&g_elementStack);
                    break;
                }
            } else if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
                BinocucomScreen_eu* box = (BinocucomScreen_eu*)&g_binocucomScreen;
                if (box->state == BINOCUCOM_STATE_OFF || (box->state == BINOCUCOM_STATE_CONVERSATION && box->sequence != 0 && ((StepSequence*)box->sequence)->state == 4)) {
                    sub = PLAYER_SUBSTATE_BINOCUCOM_LOWER;
                    break;
                }
            }
            if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_RAISE && self->binocucomRaiseAnim == 0 && g_gameClock.time - self->subStateStartTime >= 0.5f) {
                sub = PLAYER_SUBSTATE_BINOCUCOM_LOOK;
                break;
            }
            if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOWER && self->binocucomLowerAnim == 0 && g_gameClock.time - self->subStateStartTime >= 0.25f) {
                state = PLAYER_STATE_STAND;
                sub = PLAYER_SUBSTATE_NONE;
            }
            break;
        // Roll: ends when Triangle is released after the minimum roll time; steers by the stick.
        case PLAYER_STATE_ROLL:
            if (!(pad->buttons & PAD_BUTTON_TRIANGLE) && g_gameClock.time - self->stateStartTime > g_rollMinDuration) {
                sub = PLAYER_SUBSTATE_ROLL_END;
                break;
            }
            self->heading = self->stickHeading;
            break;
        case PLAYER_STATE_DECOY:
        case PLAYER_STATE_STUN:
        case PLAYER_STATE_MINE:
            if (noFloor) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_FALL;
            }
            break;
        }
        if (state == self->state && sub == self->subState) {
            break;
        }
        SetPlayerState(self, state, sub);
        toggleBinocucom = 0;
        jump = 0;
        falling = 0;
    }
    // Run the chosen state's own control for this frame.
    HandlePlayerSquareButton(self, pad);
    switch (self->state) {
    case PLAYER_STATE_WALK_EIGHT_WAY:
        SetPlayerVelocityFromHeading(self, self->eightWaySlots, self->eightWayBlend, self->stickHeading, self->stickLevel);
        break;
    case PLAYER_STATE_RUN:
        SetPlayerBlendWeights(self->stickHeading, self->stickLevel, self, self->sixWayItems, self->sixWayBlend);
        break;
    case PLAYER_STATE_HURT:
    case PLAYER_STATE_DIVE: {
        self->headingVelocity = g_zeroVector;
        PlayerNoticePlayer* animPlayer = (PlayerNoticePlayer*)self->stateAnimPlayer;
        if (animPlayer != 0) {
            AnimationTrack* track = animPlayer->anim->movedTrack;
            if (track != 0) {
                PositionCurve* curve = track->pos;
                if (curve != 0) {
                    Vec4 velocity;
                    curve->vt->eval(curve, self, animPlayer->time, animPlayer->speed, 0, 0, &velocity);
                    Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(velocity), Vu0::Scalar(-1.0f));
                }
            }
        }
        break;
    }
    case PLAYER_STATE_SWING:
        ControlPlayerOnLinkedObject(self, pad);
        break;
    case PLAYER_STATE_CLIMB:
        ControlPlayerOnPath(self, (PathPad*)pad);
        break;
    case PLAYER_STATE_AIR:
        ControlPlayerInAir(self, pad);
        break;
    case PLAYER_STATE_CONTEXT:
        ControlPlayerOnTarget(self, pad);
        break;
    case PLAYER_STATE_STAND:
    case PLAYER_STATE_MINE:
        break;
    }
    ApplyPlayerAttackHits(self);
}
