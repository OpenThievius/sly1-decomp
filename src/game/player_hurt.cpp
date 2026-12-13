// SPDX-License-Identifier: CC0-1.0
// From 0x1D4848 to 0x1D62E0 (its .rodata from 0x24DBF0, its .data from 0x274FC0, its .bss from
// 0x605550): the player's ring anchors (ResolvePlayerRingAnchors), PLAYER_STATE_HURT's step and
// update, the hits the player takes (ApplyHitToPlayer) and the callbacks that end them in a
// recovery or a death, and the rings drawn around those anchors on a shocked, burned or
// electric-rolling Sly (DrawAngleSortedRing, which the bosses' burn rings use too).
// Evidence: its end is the edge before player_contact.cpp (layout/us/files.tsv). The hurt state
// and the rings are one file: the .data runs on from the hurt callbacks' g_hurtLandingSoundPitch
// (0x275068) to g_hullAngleStep (0x27506C), which only DrawAngleSortedRing reads, and on to
// g_ringSevenPoints (0x275070). A unit holding that array has its .data on 8 (objdump -h: .data
// 2**3), so a file of the rings could start its .data only at 0x275070, leaving
// g_hullAngleStep in the file before it: built as a file of their own from 0x1D5650
// (2026-12-13), the rings put g_hullAngleStep at 0x275070 and the build differed.
// Choice: its start, the cut from player_blend.cpp, is by role (2026-12-13); player_blend.cpp's
// head gives the range the data allows. Its name is ours, after the hurt state.
#include "common.h"
#include "sound_effect_id.h"
#include "class_id.h"
#include "hit_kind.h"
#include "player_state.h"
#include "game_progress.h"
#include "button_code.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "alarm.h"
#include "attachment.h"
#include "explosive.h"
#include "screen_element.h"
#include "object_link.h"
#include "object_message.h"
#include "hit_request.h"
#include "output_buffer.h"
#include "shapes.h"
#include "globals.h"
#include "game_clock.h"
#include "placed_object.h"
#include "listed_collision_part.h"
#include "vertex_batch.h"
#include "packet_writer.h"
#include "vu0.h"
#include "ring_params.h"
#include "deferred_request.h"
#include "object_finder.h"
#include "camera.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/heap.h"
#include "functions/player_contact.h"
#include "functions/player.h"
#include "functions/target_arc.h"
#include "functions/player_hurt.h"
#include "functions/player_target.h"
#include "functions/packet_writer.h"
#include "functions/switched_collider.h"
#include "functions/math_helpers.h"
#include "functions/world.h"
#include "functions/game_progress.h"
#include "functions/placed_object.h"
#include "math_constants.h"

typedef void (*PlayerRequestFn)(void* data, Player* self);

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance);
void SortElements(void* base, u32 n, u32 size, s32 (*compare)(const void* x, const void* y));

// The player's ring anchors, by object id, each reaching 30 (60 for 0x50), and an unused zero
// entry: ResolvePlayerRingAnchors copies the first PLAYER_RING_ANCHOR_COUNT and finds each object.
#define PLAYER_RING_ANCHOR_COUNT 7
RingAnchor g_playerRingAnchors[8] = {
    { 0x35, 30.0f, NULL }, { 0x36, 30.0f, NULL }, { 0x37, 30.0f, NULL }, { 0x3A, 30.0f, NULL },
    { 0x50, 60.0f, NULL }, { 0x58, 30.0f, NULL }, { 0x170, 30.0f, NULL }, { 0, 0.0f, NULL }
};
float g_hurtHoldVelocityGain[4] = {0.0f, 10.0f, 0.00999999978f, 0.0f};
f32 g_knockbackTurnAwayRamp[4] = { 3.5f, 0.0f, 0.5f, 0.0f };
f32 g_sinkVelocity[4] = { 0.0f, 0.0f, -1000.0f, 0.0f };
f32 g_knockbackLandingVolumeCurve[4] = { -0.5f, -0.0025f, 0.0f, 0.0f };
f32 g_knockbackLandingVolumeRange[2] = { 0.0f, 0.7f };
f32 g_hurtLandingSoundPitch = 0.0f;
float g_hullAngleStep = 0.25f;
float g_ringSevenPoints[14] = {0.0f, 1.0f, 0.781831503f, 0.623489797f, 0.974927902f, -0.222520933f, 0.433883727f, -0.90096885f, -0.433883727f, -0.90096885f, -0.974927902f, -0.222520933f, -0.781831503f, 0.623489797f};
float g_ringSeventeenPoints[34] = {1.0f, 0.0f, 0.932472229f, 0.361241668f, 0.739008904f, 0.673695624f, 0.445738345f, 0.895163298f, 0.0922683626f, 0.995734155f, -0.273662984f, 0.961825669f, -0.602634609f, 0.798017204f, -0.850217164f, 0.526432157f, -0.982973099f, 0.183749512f, -0.982973099f, -0.183749512f, -0.850217164f, -0.526432157f, -0.602634609f, -0.798017204f, -0.273662984f, -0.961825669f, 0.0922683626f, -0.995734155f, 0.445738345f, -0.895163298f, 0.739008904f, -0.673695624f, 0.932472229f, -0.361241668f};

// The rings' outlines (g_ringSevenPoints, g_ringSeventeenPoints: unit circle points) and their
// textures (animation records) [inference: the shock and burn effects].
#define RING_SEVEN_POINT_COUNT 7
#define RING_SEVENTEEN_POINT_COUNT 17
#define RING_TEXTURE_ELECTRIC 0x15C
#define RING_TEXTURE_FIRE 0x15D

// Copies the player's ring anchors to the front heap and fills each anchor's object with the first
// object of its id in the player's group.
void ResolvePlayerRingAnchors(Player* self)
{
    self->ringCount = PLAYER_RING_ANCHOR_COUNT;
    self->ringAnchors = (RingAnchor*)CopyToFrontMemory(PLAYER_RING_ANCHOR_COUNT * sizeof(RingAnchor), g_playerRingAnchors);
    for (s32 i = 0; i < self->ringCount; i++) {
        RingAnchor* anchor = self->ringAnchors + i;
        anchor->obj = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, anchor->objectId, self);
    }
}

// Per-frame forces of the hurt sub-states (PLAYER_STATE_HURT's step): shocked or burned, gravity
// is canceled and the player eased to rest; in a pit, the same but for the fall the heading
// velocity asks; always turns toward the heading matrix.
void StepPlayerHurt(Player* self)
{
    Vec4 force;
    switch (self->subState) {
    // Shocked or burned: gravity canceled, eased to rest
    case PLAYER_SUBSTATE_HURT_SHOCKED:
    case PLAYER_SUBSTATE_HURT_BURNED: {
        Vec4 negate;
        Vu0::Q(negate) = Vu0::FromFloat(-1.0f);
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Q(negate));
        AddColliderForce(self, &force);
        SteerColliderTowardPosition(self, NULL, NULL, &g_zeroVector, g_hurtHoldVelocityGain, g_gameClock.dt);
        break;
    }
    // In a pit: gravity canceled, eased to rest but for the fall the heading velocity asks
    case PLAYER_SUBSTATE_PIT_SURVIVE:
    case PLAYER_SUBSTATE_DEATH_PIT: {
        Vec4 aim;
        Vec4 negate;
        Vu0::Q(negate) = Vu0::FromFloat(-1.0f);
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Q(negate));
        AddColliderForce(self, &force);
        aim = g_zeroVector;
        if (self->headingVelocity.z != 0.0f)
            aim.z = self->velocity.z;
        SteerColliderTowardPosition(self, NULL, NULL, &aim, g_hurtHoldVelocityGain, g_gameClock.dt);
        if (self->headingVelocity.z != 0.0f) {
            force = g_zeroVector;
            force.z = (-self->headingVelocity.z - aim.z) / g_gameClock.dt;
            AddColliderForce(self, &force);
        }
        break;
    }
    case PLAYER_SUBSTATE_WATER_SURVIVE: // the states that apply no force of their own
        break;
    case PLAYER_SUBSTATE_KNOCKED_DOWN:
        break;
    }
    TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnGain);
}

// Per-frame update of the hurt sub-states: knocked back, the player turns away from his motion
// and continues (RunPlayerCallback) a quarter second after landing; tossed to safety, he continues
// when the arc's time is up, takes a landing target touched just before, or else keeps the arc
// aimed at the target.
void UpdatePlayerHurt(Player* self)
{
    switch (self->subState) {
    // Turn away from the motion; once on the ground for a quarter second, continue
    case PLAYER_SUBSTATE_KNOCKED_BACK: {
        f32 moving = ArctangentOfRatio(self->velocity.y, self->velocity.x);
        self->heading = ApproachAngleWithRamp(self->heading, moving + PI, g_gameClock.dt, g_knockbackTurnAwayRamp, NULL);
        if (0.25f < g_gameClock.time - self->subStateStartTime && self->groundContact != 0) {
            RunPlayerCallback(self);
        }
        break;
    }
    // Continue when the arc's time is up; just before it, a landing target touched takes Sly;
    // otherwise keep the arc aimed at the target
    case PLAYER_SUBSTATE_TOSSED_TO_SAFETY: {
        if (self->selfPoseSource->time < g_gameClock.time) {
            RunPlayerCallback(self);
        } else if (self->touchedObject != NULL && ((OwnerSnapshotAttachment*)self->selfPoseSource)->time < g_gameClock.time + 0.25f &&
                   (IsObjectOfKind(self->touchedObject, CLASS_HOOK_SPOT) || IsObjectOfKind(self->touchedObject, CLASS_CLIMBABLE) ||
                    IsObjectOfKind(self->touchedObject, CLASS_RAIL) || IsObjectOfKind(self->touchedObject, CLASS_SPIRE_POINT) ||
                    IsObjectOfKind(self->touchedObject, CLASS_TARGET_CURVE) || IsObjectOfKind(self->touchedObject, CLASS_TARGET_POINT))) {
            if (self->pendingCallback != NULL) {
                RunPlayerCallback(self);
            } else {
                void* touched = self->touchedObject;
                SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
                s32 target = ChoosePlayerTargetByCost(self, (BaseObject*)touched);
                SetPlayerState(self, PLAYER_STATE_AIR, target);
            }
        } else {
            ComputeTargetArc(self, (TargetHit*)&self->touchedObject, ((OwnerSnapshotAttachment*)self->selfPoseSource)->time - g_gameClock.time, NULL, &self->selfPoseSource->pos, NULL);
        }
        break;
    }
    }
}

// Sets the callback RunPlayerCallback runs once.
void SetPlayerCallback(Player* self, void (*value)(Player* self))
{
    self->pendingCallback = value;
}

// Clears the pending callback flag (PLAYER_PENDING_CALLBACK), takes and clears the
// stored callback and runs it; with none, finishes a death sub-state, or else drops the player
// into a fall.
void RunPlayerCallback(Player* self)
{
    s32 flags = self->pendingFlags;
    void (*fn)(Player* self) = self->pendingCallback;

    flags &= ~PLAYER_PENDING_CALLBACK;
    self->pendingCallback = NULL;

    self->pendingFlags = flags;
    if (fn != NULL) {
        fn(self);
        return;
    }
    if ((u32)(self->subState - PLAYER_SUBSTATE_DEATH_KNOCKED) < 5) {  // one of the five deaths
        FinishPlayerDeath(self);
    } else {
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
    }
}

// The player is hit (its hit handler, a message of kind 0 to 6 from a guard or a hazard): refused
// when IsPlayerImmuneToHit says so, or it only ends a context move of mode 2 [inference: the
// barrel]; otherwise it remembers the hit and by its kind enters a sub-state of PLAYER_STATE_HURT,
// a survival one when Water Safety, Defy Gravity or a Lucky Charm saves him, a death one when not,
// with a callback to continue. Gives back whether the hit counts (hitCounted) and then sends
// event 0x17, on which the guards taunt.
s32 ApplyHitToPlayer(Player* self, HitRequest* msg)
{
    if (self->desc05()->isImmuneToHit(self, msg->kind) != 0) {
        return 0;
    }
    if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_BARREL) {
        HitRequest* held = msg;
        TriggerScriptEvent(self->heldObject, SCRIPT_EVENT_HIT, 1, &held);
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_BARREL_EXIT);
        return 0;
    }
    // Whether the hit counts: water and pits do not when the Water Safety or Defy Gravity page
    // saves Sly; a counted hit with a Lucky Charm starts the charm's protection pulse. None counts
    // while he is already hurt or scripted, during the pulse, under BUTTON_CODE_FLAG_BLOCK_REQUESTS
    // or while the pad select is held. Only water and pits get past IsPlayerImmuneToHit then (while
    // hurt, during the pulse or under the flag), and hitCounted is left as it is: once
    // RecoverPlayerFromHit has cleared it, they cost nothing
    self->lastHit = *msg;
    if (self->state != PLAYER_STATE_HURT && self->state != PLAYER_STATE_SCRIPTED && self->pulseActive == 0 && (g_buttonCodeFlags & BUTTON_CODE_FLAG_BLOCK_REQUESTS) == 0 &&
        IsPadSelectFlagHeld(self->world) == 0) {
        switch (self->lastHit.kind) {
        case HIT_KIND_WATER:
            if ((GetUsableVaultRewards() & VAULT_REWARD_WATER_SAFETY) == 0) {
                self->hitCounted = 1;
            }
            break;
        case HIT_KIND_PIT:
            if ((GetUsableVaultRewards() & VAULT_REWARD_DEFY_GRAVITY) == 0) {
                self->hitCounted = 1;
            }
            break;
        default:
            self->hitCounted = 1;
            break;
        }
        if (self->hitCounted != 0) {
            if (HasLuckyCharm() != 0) {
                self->pulseActive = 1;
                self->pulseStartTime = g_gameClock.time;
            }
        }
    }
    SetPlayerCallback(self, NULL);
    // The sub-state by the kind of hit
    switch (msg->kind) {
    // Knocked back: the hit's own reaction, or the knockback, then ContinueAfterPlayerKnockback
    case HIT_KIND_KNOCKBACK:
        StartSoundEffect(SOUND_EFFECT_HURT_HIT, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        {
            PlayerRequestFn fn = (PlayerRequestFn)self->lastHit.onPlayerHit;
            if (fn != NULL) {
                self->lastHit.onPlayerHit = NULL;
                fn(self->lastHit.context, self);
            } else {
                SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
            }
        }
        SetPlayerCallback(self, ContinueAfterPlayerKnockback);
        break;
    // Knocked down: the same, with a sound when thrown up fast, then ContinueAfterPlayerKnockdown
    case HIT_KIND_KNOCKDOWN:
        {
            PlayerRequestFn fn = (PlayerRequestFn)self->lastHit.onPlayerHit;
            if (fn != NULL) {
                self->lastHit.onPlayerHit = NULL;
                fn(self->lastHit.context, self);
            } else {
                SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
            }
        }
        if (400.0f < self->velocity.z) {
            StartSoundEffect(SOUND_EFFECT_HURT_HIT, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        }
        SetPlayerCallback(self, ContinueAfterPlayerKnockdown);
        break;
    // Held still while shocked or burned; RestorePlayerMotionAfterHold gives the motion back
    case HIT_KIND_SHOCK:
    case HIT_KIND_BURN: {
        s32 id;
        if (self->state == PLAYER_STATE_ROLL) {
            self->savedVelocity = self->savedSpin = g_zeroVector;
        } else {
            self->savedVelocity = self->velocity;
            self->savedSpin = self->angularVelocity;
        }
        self->desc02()->setVelocity(self, &g_zeroVector);
        self->desc02()->setSpin(self, &g_zeroVector);
        switch (msg->kind) {
        case HIT_KIND_SHOCK:
            id = PLAYER_SUBSTATE_HURT_SHOCKED;
            break;
        case HIT_KIND_BURN:
            id = PLAYER_SUBSTATE_HURT_BURNED;
            break;
        }
        SetPlayerState(self, PLAYER_STATE_HURT, id);
        SetPlayerCallback(self, RestorePlayerMotionAfterHold);
        break;
    }
    // Water, sinking and pits: survived when the hit does not count or a Lucky Charm takes it,
    // else a death
    case HIT_KIND_WATER:
        if (self->hitCounted == 0 || HasLuckyCharm() != 0) {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_WATER_SURVIVE);
            SetPlayerCallback(self, RecoverPlayerFromHit);
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_DROWN);
        }
        break;
    case HIT_KIND_SINK:
        self->desc02()->setVelocity(self, (Vec4*)g_sinkVelocity);
        if (HasLuckyCharm() != 0) {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_SINK_SURVIVE);
            SetPlayerCallback(self, RecoverPlayerFromHit);
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_SINK);
        }
        break;
    case HIT_KIND_PIT:
        if (self->hitCounted == 0 || HasLuckyCharm() != 0) {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_PIT_SURVIVE);
            SetPlayerCallback(self, RecoverPlayerFromHit);
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_PIT);
        }
        break;
    }
    // A counted hit is announced (0x17), on which the guards taunt
    if (self->hitCounted != 0) {
        HitNotice notice;
        notice.receiver = self;
        notice.source = msg->source;
        self->desc->sendNotification(self, OBJECT_NOTIFY_HIT, &notice);
    }
    return self->hitCounted;
}

// The callback after a knockback (HIT_KIND_KNOCKBACK): tossed onto a landing target, Sly takes
// it when a Lucky Charm saves him; otherwise he recovers with a charm; without one he dies. A
// landing sound follows, its volume from the vertical speed.
void ContinueAfterPlayerKnockback(Player* self)
{
    // Tossed toward a landing target: with a Lucky Charm, Sly lands on it, else he dies
    if (self->subState == PLAYER_SUBSTATE_TOSSED_TO_SAFETY && self->touchedObject != NULL &&
        (IsObjectOfKind(self->touchedObject, CLASS_CLIMBABLE) || IsObjectOfKind(self->touchedObject, CLASS_RAIL) ||
         IsObjectOfKind(self->touchedObject, CLASS_SPIRE_POINT) || IsObjectOfKind(self->touchedObject, CLASS_TARGET_CURVE) ||
         IsObjectOfKind(self->touchedObject, CLASS_TARGET_POINT) || IsObjectOfKind(self->touchedObject, CLASS_HOOK_SPOT))) {
        if (HasLuckyCharm()) {
            FinishSwitchedCollider(self);
            void* touched = self->touchedObject;
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            SetPlayerState(self, PLAYER_STATE_AIR, ChoosePlayerTargetByCost(self, (BaseObject*)touched));
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_KNOCKED);
        }
    } else {
        // Otherwise a Lucky Charm lets him recover, else he dies
        if (HasLuckyCharm()) {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_HURT_RECOVER);
            SetPlayerCallback(self, RecoverPlayerFromHit);
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_KNOCKED);
        }
    }
    // The landing sound, louder the faster he falls
    if (self->state == PLAYER_STATE_HURT) {
        f32 verticalSpeed = self->velocity.z;
        f32 volume = g_knockbackLandingVolumeCurve[0] + verticalSpeed * (g_knockbackLandingVolumeCurve[1] + verticalSpeed * g_knockbackLandingVolumeCurve[2]);
        f32 quietest = g_knockbackLandingVolumeRange[0];
        f32 loudest = g_knockbackLandingVolumeRange[1];
        if (volume < quietest) {
            volume = quietest;
        } else if (loudest < volume) {
            volume = loudest;
        }
        StartSoundEffect(SOUND_EFFECT_LAND, NULL, NULL, NULL, 0.0f, 0.0f, volume, g_hurtLandingSoundPitch, 0.0f, NULL, NULL);
    }
}

// After a knockdown's knockback: plays the knocked-down sound, puts the player down on the ground
// (PLAYER_SUBSTATE_KNOCKED_DOWN) and sets RecoverPlayerOrDie as the callback for when that ends.
void ContinueAfterPlayerKnockdown(Player* self)
{
    StartSoundEffect(SOUND_EFFECT_HURT_KNOCKED_DOWN, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
    SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_DOWN);
    SetPlayerCallback(self, RecoverPlayerOrDie);
}

// The callback of PLAYER_SUBSTATE_KNOCKED_DOWN: Sly recovers (RecoverPlayerFromHit, its hit recovery) when a
// Lucky Charm takes the hit, else he dies (PLAYER_SUBSTATE_DEATH_KNOCKED).
void RecoverPlayerOrDie(Player* self)
{
    if (HasLuckyCharm()) {
        self->desc05()->finishHit(self);
    } else {
        SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_KNOCKED);
    }
}

// Gives the player back the velocity and spin held during a shock or burn (its setVelocity and
// setSpin methods), then recovers (its hit recovery) when a Lucky
// Charm takes the hit, else dies (PLAYER_SUBSTATE_DEATH_KNOCKED).
void RestorePlayerMotionAfterHold(Player* self)
{
    self->desc02()->setVelocity(self, &self->savedVelocity);
    self->desc02()->setSpin(self, &self->savedSpin);
    if (HasLuckyCharm()) {
        self->desc05()->finishHit(self);
    } else {
        SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_KNOCKED);
    }
}

// Whether a hit of the given kind cannot touch the player now (the isImmuneToHit slot that
// ApplyHitToPlayer asks): for water and pits by his state and sub-state, for the others while
// hurt or scripted, during a Lucky Charm's pulse, under the button flag or while the pad select
// is held.
s32 IsPlayerImmuneToHit(Player* self, s32 kind)
{
    s32 state;
    s32 mode;
    // Water and pits, by the state: not again while surviving or dying of one, not in most
    // context moves or some air sub-states, nor on a swing, climb or ledge; else only when
    // scripted or while the pad select is held
    if (kind == HIT_KIND_WATER || kind == HIT_KIND_PIT) {
        switch (self->state) {
        case PLAYER_STATE_HURT:
            switch (self->subState) {
            case PLAYER_SUBSTATE_WATER_SURVIVE:
            case PLAYER_SUBSTATE_PIT_SURVIVE:
            case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
            case PLAYER_SUBSTATE_DEATH_DROWN:
            case PLAYER_SUBSTATE_DEATH_PIT:
                return 1;
            case PLAYER_SUBSTATE_SINK_SURVIVE:
            case PLAYER_SUBSTATE_KNOCKED_DOWN:
            case PLAYER_SUBSTATE_KNOCKED_BACK:
            case PLAYER_SUBSTATE_DEATH_KNOCKED:
            case PLAYER_SUBSTATE_DEATH_COLLAPSE:
            default:
                return 0;
            }
        case PLAYER_STATE_CONTEXT:
            mode = self->contextMode;
            if (mode != PLAYER_CONTEXT_MODE_INVISIBLE && mode != PLAYER_CONTEXT_MODE_REACH) {
                return 1;
            }
            return 0;
        case PLAYER_STATE_AIR:
            // The automatic leaps (PLAYER_SUBSTATE_LEAP_TO_TARGET up to the context sub-states);
            // the other air sub-states as below
            if (self->subState < PLAYER_SUBSTATE_CONTEXT_IDLE) {
                if (!(self->subState < PLAYER_SUBSTATE_LEAP_TO_TARGET)) return 1;
            }
        case PLAYER_STATE_WALK_EIGHT_WAY:
        default: {
            return self->state == PLAYER_STATE_SCRIPTED || IsPadSelectFlagHeld((World*)self->world) != 0;
        }
        case PLAYER_STATE_SWING:
        case PLAYER_STATE_CLIMB:
        case PLAYER_STATE_LEDGE_HANG:
            return 1;
        }
    }
    // Any other hit: not while hurt or scripted, during the charm's pulse, under the button flag
    // or while the pad select is held
    state = self->state;
    if (state == PLAYER_STATE_HURT || state == PLAYER_STATE_SCRIPTED || self->pulseActive != 0 ||
        (g_buttonCodeFlags & BUTTON_CODE_FLAG_BLOCK_REQUESTS) != 0 || IsPadSelectFlagHeld((World*)self->world) != 0) {
        return 1;
    }
    return 0;
}

// Ends a death sub-state: sets the object's crossfade ratio to 1 through its tree and loses a life
// (LoseLife).
void FinishPlayerDeath(void* self)
{
    SetCrossfadeRatioDeep((PlacedObject*)self, 1.0f);
    LoseLife();
}

// A point of the ring in camera space and its angle about the center.
struct __attribute__((aligned(16))) RingEntry {
    Vec4 pos;               // 0x00
    f32 angle;              // 0x10
    u8 pad14[0x20 - 0x14];
};

// The comparison for SortElements on ring entries: -1 when a's angle is lower than b's, else 1 (so
// ascending by angle).
s32 CompareSortedTargets(RingEntry* a, RingEntry* b) { if (a->angle < b->angle) return -1; return 1; }

// The ring around a set of anchors: the points projected into camera space, the lowest first,
// sorted by angle about it, the hull (a Graham scan against the z axis), the points where the
// hull crosses the center's x, the angles about the center, the gaps filled every g_hullAngleStep
// radians, then the strip drawn once per texture with two rows of the three.
void DrawAngleSortedRing(Vec4* at, s32 nOffsets, Point2* offsets, s32 nAnchors, RingAnchor* anchors, RingParams* params, DeferredRequest* request)
{
    RingEntry entries[256];
    Vec4 point;
    Vec4 center;
    f32 lowest = F32_MAX;
    RingEntry* lowestEntry = NULL;
    s32 count = 0;
    s32 i;
    s32 next;
    RingEntry* entry;
    Vu0::Vec base;
    // Project each anchor's offsets into camera space, at the center's depth, keeping the lowest
    ProjectPointToCamera(g_camera, at, (f32*)&center);
    for (s32 j = 0; j < nAnchors; j++) {
        RingAnchor* anchor = &anchors[j];
        for (s32 k = 0; k < nOffsets; k++) {
            Point2* offset = &offsets[k];
            f32 reach = anchor->scale;
            Camera* camera = g_camera;
            base = Vu0::Vec::Of(anchor->obj->worldPos);
            Vu0::Vec alongX = Vu0::Vec::Scalar(offset->x * reach);
            Vu0::Vec cameraX = Vu0::Vec::Of(camera->rotationMatrix.r[1]);
            Vu0::Vec alongY = Vu0::Vec::Scalar(offset->y * reach);
            Vu0::Vec cameraY = Vu0::Vec::Of(camera->rotationMatrix.r[2]);
            *(Vu0::Vec*)&point = Vu0::MulAddX2(base, cameraX, alongX, cameraY, alongY);
            entry = &entries[count];
            ProjectPointToCamera(g_camera, &point, (f32*)entry);
            count++;
            entry->pos.z = center.z;
            if (entry->pos.y < lowest) {
                lowest = entry->pos.y;
                lowestEntry = entry;
            }
        }
    }
    // The lowest point first, the rest sorted by their angle about it
    {
        RingEntry swap = *lowestEntry;
        *lowestEntry = entries[0];
        entries[0] = swap;
    }
    for (s32 j = 1; j < count; j++) {
        Vec4 fromCenter;
        entry = &entries[j];
        *(Vu0::Vec*)&fromCenter = Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(entries[0].pos));
        entry->angle = ArctangentOfRatio(fromCenter.y, fromCenter.x);
    }
    SortElements(&entries[1], count - 1, sizeof(RingEntry), (s32 (*)(const void*, const void*))CompareSortedTargets);
    // The convex hull (Graham scan), closed by its first point
    RingEntry* top = entries;
    for (i = 0; i < count;) {
        next = i + 1;
        entry = &entries[i];
        while (top >= &entries[2]) {
            Vu0::Vec edgeNormal = Vu0::Cross(Vu0::Sub(Vu0::Vec::Of(top[-1].pos), Vu0::Vec::Of(top[-2].pos)), Vu0::Vec::Of(g_unitZVector));
            if (Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(top[-2].pos)), edgeNormal)) < 0.0f) {
                break;
            }
            top--;
        }
        *top = *entry;
        top++;
        i = next;
    }
    count = top - entries;
    entries[count] = entries[0];
    // The hull's center, from its bounds
    Vec4 boundsMin;
    Vec4 boundsMax;
    boundsMin = boundsMax = center;
    for (i = count - 1; i >= 0; i--) {
        entry = &entries[i];
        *(Vu0::Vec*)&boundsMin = Vu0::Min(Vu0::Vec::Of(boundsMin), Vu0::Vec::Of(entry->pos));
        *(Vu0::Vec*)&boundsMax = Vu0::Max(Vu0::Vec::Of(boundsMax), Vu0::Vec::Of(entry->pos));
    }
    *(Vu0::Vec*)&center = Vu0::MulXSum(Vu0::Vec::Of(boundsMin), Vu0::Vec::Scalar(0.5f), Vu0::Vec::Of(boundsMax), Vu0::Vec::Scalar(0.5f));
    // Add the points where the hull crosses the center's x
    for (i = count - 1; i >= 0; i--) {
        entry = &entries[i];
        f32 x0 = entry[0].pos.x;
        f32 x1 = entry[1].pos.x;
        if ((x0 - center.x) * (x1 - center.x) < 0.0f) {
            f32 fraction = (center.x - x0) / (x1 - x0);
            Vu0::Vec s0 = Vu0::Vec::Scalar(1.0f - fraction);
            Vu0::Vec p0 = Vu0::Vec::Of(entry[0].pos);
            Vu0::Vec s1 = Vu0::Vec::Scalar(fraction);
            Vu0::Vec p1 = Vu0::Vec::Of(entry[1].pos);
            *(Vu0::Vec*)&entries[count++].pos = Vu0::MulXSum(p0, s0, p1, s1);
        }
    }
    // Sort the points by their angle about the center
    for (i = count - 1; i >= 0; i--) {
        Vec4 fromCenter;
        entry = &entries[i];
        *(Vu0::Vec*)&fromCenter = Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(center));
        entry->angle = WrapAngle(ArctangentOfRatio(fromCenter.y, fromCenter.x));
    }
    SortElements(entries, count, sizeof(RingEntry), (s32 (*)(const void*, const void*))CompareSortedTargets);
    entries[count] = entries[0];
    // Fill each gap wider than g_hullAngleStep with points along its edge, and sort again
    {
        Vu0::Vec prev = Vu0::Vec::Of(entry[count].pos);
        f32 prevAngle = entry[count].angle;
        for (i = count - 1; i >= 0;) {
            s32 down = i - 1;
            Vu0::Vec from;
            Vu0::Vec to;
            from = prev;
            to = Vu0::Vec::Of(entries[i].pos);
            prev = to;
            f32 angle = prevAngle;
            prevAngle = entries[i].angle;
            s32 steps = (s32)(__builtin_fabsf(WrapAngle(angle - prevAngle)) / g_hullAngleStep);
            if (steps > 0) {
                for (i = 0; i < steps;) {
                    i++;
                    f32 fraction = (f32)i / (f32)(steps + 1);
                    Vec4 fromCenter;
                    entry = &entries[count++];
                    *(Vu0::Vec*)&entry->pos = Vu0::MulXSum(to, Vu0::Vec::Scalar(1.0f - fraction), from, Vu0::Vec::Scalar(fraction));
                    *(Vu0::Vec*)&fromCenter = Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(center));
                    entry->angle = ArctangentOfRatio(fromCenter.y, fromCenter.x);
                }
            }
            i = down;
        }
    }
    SortElements(entries, count, sizeof(RingEntry), (s32 (*)(const void*, const void*))CompareSortedTargets);
    entries[count] = entries[0];
    // Draw: each row's shape scaled by the depth
    VertexBatch batch;
    InitVertexBatch(&batch);
    BeginDmaTag(&g_vifPacketWriter);
    SetVertexBatchTransform(&batch, (u8*)&g_zeroVector, (u8*)&g_identityMatrix);
    Vec4 rows[3];
    s32 row;
    for (row = 0; row < 3; row++) {
        rows[row] = *(Vec4*)&params->rows[row].shape;
        rows[row].x = rows[row].x / center.z;
        rows[row].z = rows[row].z * center.z;
    }
    // For each texture, a strip between two of the three rows: u runs round the ring (in mode 1
    // by the angle from straight up) and scrolls with time
    for (s32 strip = 0; strip < 2; strip++) {
        AnimRecord* texture = params->textures[strip];
        if (texture == NULL) {
            continue;
        }
        f32 prev = -PI;
        SetVertexBatchMode(&batch, texture);
        f32 scroll = WrapModulo(g_gameClock.time * params->rate, 1.0f);
        for (i = 0; i <= count;) {
            Vec4 fromCenter;
            f32 texCoord[2];
            next = i + 1;
            entry = &entries[i];
            *(Vu0::Vec*)&fromCenter = Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(center));
            f32 angle = entry->angle;
            while (angle < prev) {
                angle += 2.0f * PI;
            }
            prev = angle;
            switch (params->mode) {
            case 0:
            default:
                texCoord[0] = scroll + params->uScale * angle * (1.0f / (2.0f * PI));
                break;
            case 1:
                texCoord[0] = scroll + params->uScale * __builtin_fabsf(WrapAngle(angle - PI / 2.0f)) * (1.0f / (2.0f * PI));
                break;
            }
            for (row = strip; row <= strip + 1; row++) {
                texCoord[1] = params->rows[row].v;
                f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Vec::Of(fromCenter)));
                Vu0::Vec radiusScale = Vu0::Vec::Scalar(((rows + row)->x + distance * ((rows + row)->y + distance * (rows + row)->z)) / distance);
                *(Vu0::Vec*)&point = Vu0::MulAddX2(Vu0::Vec::Of(center), Vu0::Vec::Of(fromCenter), radiusScale, Vu0::Vec::Of(g_unitZVector), Vu0::Vec::ScalarAtValue(params->rows[row].lift));
                UnprojectCameraPoint(g_camera, (f32*)&point, &point);
                SetVertexTexCoord(&batch, (U64P*)texCoord);
                Rgba4 color = *(Rgba4*)&params->rows[row].color;
                SetVertexColor(&batch, &color);
                SetVertexPosition(&batch, (Vec3*)&point);
                AddVertex(&batch, 0);
            }
            i = next;
        }
        FlushVertexBatch(&batch);
    }
    CloseDmaTag(&g_vifPacketWriter);
    DestroyVertexBatch(&batch, 2);
}

// The three rings each keep their parameter block as a function-local static with a brace
// initializer (include/ring_params.h); the textures are looked up at every call. Each is a
// deferred request's callback (QueuePlayerEffectRingDraw), the player the request's argument.
// The shock ring: the electric texture in the second strip only, around the player's ring anchors.
void DrawPlayerShockRing(DeferredRequest* request)
{
    Player* player = request->player;
    static RingParams params = {
        0, 5.0f, 1.0f,
        {
            { { 0.0f, 0.0f, 0.0f }, 0.0f, 0.0f, RingColor(0x00000000) },
            { { 0.0f, 1.0f, 0.0f }, 0.5f, -100.0f, RingColor(0xFFFFFFFF) },
            { { 75.0f, 1.0f, 0.0f }, 1.0f, 0.0f, RingColor(0xFFFFFFFF) },
        },
    };
    params.textures[0] = NULL;
    params.textures[1] = FindAnimRecord(RING_TEXTURE_ELECTRIC);
    DrawAngleSortedRing(&player->worldPos, RING_SEVEN_POINT_COUNT, (Point2*)g_ringSevenPoints, player->ringCount, player->ringAnchors, &params, request);
}

// The burn ring: the fire texture in both strips, its u from the angle's distance to upright,
// around the player's ring anchors.
void DrawPlayerBurnRing(DeferredRequest* request)
{
    Player* player = request->player;
    static RingParams params = {
        1, 5.0f, 0.5f,
        {
            { { 0.0f, 0.0f, 0.0f }, 0.0f, 100.0f, RingColor(0x80FFFFFF) },
            { { 0.0f, 0.5f, 0.0f }, 0.0f, 50.0f, RingColor(0x80FFFFFF) },
            { { 75.0f, 1.0f, 0.0f }, 1.0f, -100.0f, RingColor(0x80FFFFFF) },
        },
    };
    AnimRecord* texture = FindAnimRecord(RING_TEXTURE_FIRE);
    params.textures[1] = texture;
    params.textures[0] = texture;
    DrawAngleSortedRing(&player->worldPos, RING_SEVEN_POINT_COUNT, (Point2*)g_ringSevenPoints, player->ringCount, player->ringAnchors, &params, request);
}

// The electric ring of a Roll: the electric texture around the player alone (one anchor reaching
// 60, outlined by 17 points).
void DrawPlayerElectricRollRing(DeferredRequest* request)
{
    Player* player = request->player;
    static RingParams params = {
        0, 5.0f, 1.0f,
        {
            { { 0.0f, 0.0f, 0.0f }, 0.0f, 0.0f, RingColor(0x00000000) },
            { { 0.0f, 1.0f, 0.0f }, 0.5f, -100.0f, RingColor(0xFFFFFFFF) },
            { { 25.0f, 1.0f, 0.0f }, 1.0f, 0.0f, RingColor(0xFFFFFFFF) },
        },
    };
    RingAnchor anchor;
    params.textures[0] = NULL;
    params.textures[1] = FindAnimRecord(RING_TEXTURE_ELECTRIC);
    anchor.scale = 60.0f;
    anchor.obj = (PlacedObject*)player;
    DrawAngleSortedRing(&player->worldPos, RING_SEVENTEEN_POINT_COUNT, (Point2*)g_ringSeventeenPoints, 1, &anchor, &params, request);
}
