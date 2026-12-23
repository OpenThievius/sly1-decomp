// SPDX-License-Identifier: CC0-1.0
// Sly hurt: the hits he takes (ApplyHitToPlayer), PLAYER_STATE_HURT's steps, the recovery or death
// each hit ends in, and the rings drawn around him while he is shocked, burned or rolling with the
// Electric Roll (DrawRingAroundAnchors, which the bosses' burn rings use too).
#include "common.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "class_id.h"
#include "hit_kind.h"
#include "player_state.h"
#include "game_progress.h"
#include "button_code.h"
#include "controllable.h"
#include "shapes.h"
#include "pose_source.h"
#include "hit_request.h"
#include "game_clock.h"
#include "placed_object.h"
#include "barrel.h"
#include "vertex_batch.h"
#include "vu0.h"
#include "ring_params.h"
#include "deferred_request.h"
#include "object_finder.h"
#include "camera.h"
#include "functions/material.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/heap.h"
#include "functions/player_contact.h"
#include "functions/player.h"
#include "functions/player_leap.h"
#include "functions/player_hurt.h"
#include "functions/player_target.h"
#include "functions/packet_writer.h"
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/world.h"
#include "functions/game_progress.h"
#include "functions/placed_object.h"
#include "math_constants.h"
#include "functions/sound_system.h"
#include "functions/sort.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/pad_input.h"
#include "functions/render_frame.h"
#include "libm.h"
#include "scalar_math.h"
#include "level_data_ids.h"

// The parts of Sly a ring goes around, and how far around each it reaches.
#define PLAYER_RING_ANCHOR_COUNT 7
RingAnchor g_playerRingAnchors[PLAYER_RING_ANCHOR_COUNT] = {
    { LEFT_HAND_ID, 30.0f, NULL },
    { RIGHT_HAND_ID, 30.0f, NULL },
    { LEFT_FOOT_TIP_ID, 30.0f, NULL },
    { RIGHT_FOOT_TIP_ID, 30.0f, NULL },
    { HEAD_ID, 60.0f, NULL },
    { TAIL_END_ID, 30.0f, NULL },
    { CANE_TIP_ID, 30.0f, NULL },
};
SpringGains g_hurtHoldVelocityGain = { { 0.0f, 10.0f, 0.01f, 0.0f } };
RampProfile g_knockbackTurnAwayRamp = { 3.5f, 0.0f, 0.5f, 0.0f };
Vec4 g_sinkVelocity = { 0.0f, 0.0f, -1000.0f, 0.0f };
PaddedQuadratic g_knockbackLandingVolumeCurve = { { -0.5f, -0.0025f, 0.0f } };
ValueRange g_knockbackLandingVolumeRange = { 0.0f, 0.7f };
f32 g_hurtLandingSoundPitch = 0.0f;
f32 g_ringFillAngleStep = 0.25f;
// The outlines of a ring around each anchor: a circle in seven and in seventeen points.
Point2 g_ringSevenPoints[] = {
    { 0.0f, 1.0f },
    { 0.7818315f, 0.6234898f },
    { 0.9749279f, -0.22252093f },
    { 0.43388373f, -0.90096885f },
    { -0.43388373f, -0.90096885f },
    { -0.9749279f, -0.22252093f },
    { -0.7818315f, 0.6234898f }
};
Point2 g_ringSeventeenPoints[] = {
    { 1.0f, 0.0f },
    { 0.9324722f, 0.36124167f },
    { 0.7390089f, 0.6736956f },
    { 0.44573835f, 0.8951633f },
    { 0.09226836f, 0.99573416f },
    { -0.27366298f, 0.96182567f },
    { -0.6026346f, 0.7980172f },
    { -0.85021716f, 0.52643216f },
    { -0.9829731f, 0.18374951f },
    { -0.9829731f, -0.18374951f },
    { -0.85021716f, -0.52643216f },
    { -0.6026346f, -0.7980172f },
    { -0.27366298f, -0.96182567f },
    { 0.09226836f, -0.99573416f },
    { 0.44573835f, -0.8951633f },
    { 0.7390089f, -0.6736956f },
    { 0.9324722f, -0.36124167f }
};

// Finds the parts of Sly his rings go around.
void ResolvePlayerRingAnchors(Player* self)
{
    self->ringCount = PLAYER_RING_ANCHOR_COUNT;
    self->ringAnchors = (RingAnchor*)CopyToFrontMemory(PLAYER_RING_ANCHOR_COUNT * sizeof(RingAnchor), g_playerRingAnchors);
    for (s32 i = 0; i < self->ringCount; i++) {
        RingAnchor* anchor = &self->ringAnchors[i];
        anchor->obj = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, anchor->objectId, self);
    }
}

// The step of PLAYER_STATE_HURT: shocked, burned or in a pit, Sly hangs still, but for the fall the
// pit's clips give him. He turns to his heading throughout.
void StepPlayerHurt(Player* self)
{
    Vec4 force;
    switch (self->subState) {
    case PLAYER_SUBSTATE_HURT_SHOCKED:
    case PLAYER_SUBSTATE_HURT_BURNED: {
        Vec4 minusOne;
        Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Q(minusOne));
        AddColliderForce(self, &force);
        SteerColliderTowardPosition(self, NULL, NULL, &g_zeroVector, g_hurtHoldVelocityGain.gains, g_gameClock.dt);
        break;
    }
    case PLAYER_SUBSTATE_PIT_SURVIVE:
    case PLAYER_SUBSTATE_DEATH_PIT: {
        Vec4 wanted;
        Vec4 minusOne;
        Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Q(minusOne));
        AddColliderForce(self, &force);
        wanted = g_zeroVector;
        if (self->headingVelocity.z != 0.0f) {
            wanted.z = self->velocity.z;
        }
        SteerColliderTowardPosition(self, NULL, NULL, &wanted, g_hurtHoldVelocityGain.gains, g_gameClock.dt);
        if (self->headingVelocity.z != 0.0f) {
            force = g_zeroVector;
            force.z = (-self->headingVelocity.z - wanted.z) / g_gameClock.dt;
            AddColliderForce(self, &force);
        }
        break;
    }
    case PLAYER_SUBSTATE_WATER_SURVIVE:
    case PLAYER_SUBSTATE_KNOCKED_DOWN:
        break;
    }
    TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnRamp);
}

// The update of PLAYER_STATE_HURT. Knocked back, Sly turns away from his flight and goes on a
// quarter second into it, once he touches the ground. Tossed to safety, he goes on when the toss
// ends, or takes hold of a hook, a climbable or a sneak, rail or spire target in its last quarter
// second.
void UpdatePlayerHurt(Player* self)
{
    switch (self->subState) {
    case PLAYER_SUBSTATE_KNOCKED_BACK: {
        f32 flight = ArctangentOfRatio(self->velocity.y, self->velocity.x);
        self->heading = ApproachAngleWithRamp(self->heading, flight + PI, g_gameClock.dt, &g_knockbackTurnAwayRamp.ramp, NULL);
        if (g_gameClock.time - self->subStateStartTime > 0.25f && self->groundContact) {
            RunPlayerHurtCallback(self);
        }
        break;
    }
    case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
        if (self->landingPoseSource->endTime < g_gameClock.time) {
            RunPlayerHurtCallback(self);
        } else if (self->tossTarget.obj && self->landingPoseSource->endTime < g_gameClock.time + 0.25f
                   && (IsObjectOfKind(self->tossTarget.obj, CLASS_HOOK_SPOT)
                       || IsObjectOfKind(self->tossTarget.obj, CLASS_CLIMBABLE)
                       || IsObjectOfKind(self->tossTarget.obj, CLASS_RAIL)
                       || IsObjectOfKind(self->tossTarget.obj, CLASS_SPIRE_POINT)
                       || IsObjectOfKind(self->tossTarget.obj, CLASS_SNEAK_CURVE)
                       || IsObjectOfKind(self->tossTarget.obj, CLASS_SNEAK_POINT))) {
            if (self->hurtCallback) {
                RunPlayerHurtCallback(self);
            } else {
                BaseObject* target = self->tossTarget.obj;
                SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
                SetPlayerState(self, PLAYER_STATE_AIR, ChoosePlayerLeapTarget(self, target));
            }
        } else {
            // Keep the arc's end on the target as it moves.
            ComputeTargetArc(self, &self->tossTarget, self->landingPoseSource->endTime - g_gameClock.time, NULL,
                             &self->landingPoseSource->pos, NULL);
        }
        break;
    }
}

// Sets what follows the hurt sub-state (RunPlayerHurtCallback).
void SetPlayerHurtCallback(Player* self, void (*callback)(Player* self))
{
    self->hurtCallback = callback;
}

// Ends a hurt sub-state: calls what was set to follow it, once; with nothing set, a death costs a
// life and anything else drops Sly into a fall.
void RunPlayerHurtCallback(Player* self)
{
    void (*callback)(Player* self) = self->hurtCallback;
    self->pendingFlags &= ~PLAYER_PENDING_HURT_CALLBACK;
    self->hurtCallback = NULL;
    if (callback) {
        callback(self);
        return;
    }
    if (self->subState >= PLAYER_SUBSTATE_DEATH_KNOCKED && self->subState <= PLAYER_SUBSTATE_DEATH_SINK) {
        FinishPlayerDeath(self);
    } else {
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
    }
}

// Sends Sly flying: as the hit has it, or knocked back.
static inline void KnockPlayerBack(Player* self)
{
    PlayerHitReactionFn onHit = self->lastHit.onPlayerHit;
    if (onHit) {
        self->lastHit.onPlayerHit = NULL;
        onHit(self->lastHit.context, self);
    } else {
        SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
    }
}

// Sly is hit. Unless he is immune to it, or in a barrel that takes it for him, he goes into
// PLAYER_STATE_HURT by the kind of hit, with what follows set to end in a recovery or a death.
// Returns whether the hit costs a Lucky Charm or a life, as any does but a fall in water or a
// pit with the page that saves him from it.
s32 ApplyHitToPlayer(Player* self, HitRequest* hit)
{
    if (self->descriptor()->isImmuneToHit(self, hit->kind)) {
        return 0;
    }
    if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_BARREL) {
        HitRequest* argument = hit;
        TriggerScriptEvent(self->barrel, SCRIPT_EVENT_HIT, 1, &argument);
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_BARREL_EXIT);
        return 0;
    }
    self->lastHit = *hit;
    // Water and a pit take him even while he is hurt or protected, but cost nothing more then.
    if (self->state != PLAYER_STATE_HURT && self->state != PLAYER_STATE_SCRIPTED && !self->pulseActive &&
        (g_buttonCodeFlags & BUTTON_CODE_FLAG_INVINCIBLE) == 0 && !IsPadSelectFlagHeld(self->world)) {
        switch (self->lastHit.kind) {
        case HIT_KIND_WATER:
            if (!(GetUsableVaultRewards() & VAULT_REWARD_WATER_SAFETY)) {
                self->hitCounted = 1;
            }
            break;
        case HIT_KIND_PIT:
            if (!(GetUsableVaultRewards() & VAULT_REWARD_DEFY_GRAVITY)) {
                self->hitCounted = 1;
            }
            break;
        default:
            self->hitCounted = 1;
            break;
        }
        if (self->hitCounted && HasLuckyCharm()) {
            self->pulseActive = 1;
            self->pulseStartTime = g_gameClock.time;
        }
    }
    SetPlayerHurtCallback(self, NULL);
    switch (hit->kind) {
    case HIT_KIND_KNOCKBACK:
        StartSoundEffect(SOUND_EFFECT_HURT_HIT, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, 1.0f,
                         0.0f, 0.0f, NULL, NULL);
        KnockPlayerBack(self);
        SetPlayerHurtCallback(self, ContinueAfterPlayerKnockback);
        break;
    case HIT_KIND_KNOCKDOWN:
        KnockPlayerBack(self);
        if (self->velocity.z > 400.0f) {
            StartSoundEffect(SOUND_EFFECT_HURT_HIT, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE,
                             1.0f, 0.0f, 0.0f, NULL, NULL);
        }
        SetPlayerHurtCallback(self, ContinueAfterPlayerKnockdown);
        break;
    case HIT_KIND_SHOCK:
    case HIT_KIND_BURN: {
        s32 subState;
        if (self->state == PLAYER_STATE_ROLL) {
            self->savedVelocity = self->savedSpin = g_zeroVector;
        } else {
            self->savedVelocity = self->velocity;
            self->savedSpin = self->spin;
        }
        self->descriptor()->setVelocity(self, &g_zeroVector);
        self->descriptor()->setSpin(self, &g_zeroVector);
        switch (hit->kind) {
        case HIT_KIND_SHOCK:
            subState = PLAYER_SUBSTATE_HURT_SHOCKED;
            break;
        case HIT_KIND_BURN:
            subState = PLAYER_SUBSTATE_HURT_BURNED;
            break;
        }
        SetPlayerState(self, PLAYER_STATE_HURT, subState);
        SetPlayerHurtCallback(self, RestorePlayerMotionAfterHold);
        break;
    }
    case HIT_KIND_WATER:
        if (!self->hitCounted || HasLuckyCharm()) {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_WATER_SURVIVE);
            SetPlayerHurtCallback(self, RecoverPlayerFromHit);
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_DROWN);
        }
        break;
    case HIT_KIND_SINK:
        self->descriptor()->setVelocity(self, &g_sinkVelocity);
        if (HasLuckyCharm()) {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_SINK_SURVIVE);
            SetPlayerHurtCallback(self, RecoverPlayerFromHit);
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_SINK);
        }
        break;
    case HIT_KIND_PIT:
        if (!self->hitCounted || HasLuckyCharm()) {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_PIT_SURVIVE);
            SetPlayerHurtCallback(self, RecoverPlayerFromHit);
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_PIT);
        }
        break;
    }
    if (self->hitCounted) {
        HitNotice notice;
        notice.receiver = self;
        notice.source = hit->source;
        self->desc->sendNotification(self, OBJECT_NOTIFY_HIT, &notice);
    }
    return self->hitCounted;
}

// Sly lands from a knockback: with a Lucky Charm he recovers, or takes hold of the target he was
// tossed at; without one he dies. He lands the louder the faster he fell.
void ContinueAfterPlayerKnockback(Player* self)
{
    if (self->subState == PLAYER_SUBSTATE_TOSSED_TO_SAFETY && self->tossTarget.obj &&
        (IsObjectOfKind(self->tossTarget.obj, CLASS_CLIMBABLE) || IsObjectOfKind(self->tossTarget.obj, CLASS_RAIL) ||
         IsObjectOfKind(self->tossTarget.obj, CLASS_SPIRE_POINT) || IsObjectOfKind(self->tossTarget.obj, CLASS_SNEAK_CURVE) ||
         IsObjectOfKind(self->tossTarget.obj, CLASS_SNEAK_POINT) || IsObjectOfKind(self->tossTarget.obj, CLASS_HOOK_SPOT))) {
        if (HasLuckyCharm()) {
            // Bug: hitCounted stays set, so a fall in water or a pit after this costs a charm or a life even while he
            // is protected.
            FinishControllableHit(self);
            BaseObject* target = self->tossTarget.obj;
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            SetPlayerState(self, PLAYER_STATE_AIR, ChoosePlayerLeapTarget(self, target));
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_KNOCKED);
        }
    } else {
        if (HasLuckyCharm()) {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_HURT_RECOVER);
            SetPlayerHurtCallback(self, RecoverPlayerFromHit);
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_KNOCKED);
        }
    }
    if (self->state == PLAYER_STATE_HURT) {
        f32 volume = ClampBetween(g_knockbackLandingVolumeCurve.Eval(self->velocity.z),
                                  g_knockbackLandingVolumeRange.lo, g_knockbackLandingVolumeRange.hi);
        StartSoundEffect(SOUND_EFFECT_LAND, NULL, NULL, NULL, 0.0f, 0.0f, volume, g_hurtLandingSoundPitch, 0.0f, NULL, NULL);
    }
}

// Sly lands from a knockdown: he stays down a moment first.
void ContinueAfterPlayerKnockdown(Player* self)
{
    StartSoundEffect(SOUND_EFFECT_HURT_KNOCKED_DOWN, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE,
                     1.0f, 0.0f, 0.0f, NULL, NULL);
    SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_DOWN);
    SetPlayerHurtCallback(self, RecoverPlayerOrDie);
}

// Sly recovers if a Lucky Charm takes the hit, else he dies.
void RecoverPlayerOrDie(Player* self)
{
    if (HasLuckyCharm()) {
        self->descriptor()->finishHit(self);
    } else {
        SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_KNOCKED);
    }
}

// The end of a shock or a burn: gives Sly back the motion it held, then he recovers or dies.
void RestorePlayerMotionAfterHold(Player* self)
{
    self->descriptor()->setVelocity(self, &self->savedVelocity);
    self->descriptor()->setSpin(self, &self->savedSpin);
    if (HasLuckyCharm()) {
        self->descriptor()->finishHit(self);
    } else {
        SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_KNOCKED);
    }
}

// Whether a hit of this kind cannot touch Sly now. Water and pits do unless he is already in one,
// or hangs on or leaps to something; any other hit does not while he is hurt or protected.
s32 IsPlayerImmuneToHit(Player* self, s32 kind)
{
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
            if (self->contextMode != PLAYER_CONTEXT_MODE_INVISIBLE && self->contextMode != PLAYER_CONTEXT_MODE_REACH) {
                return 1;
            }
            return 0;
        case PLAYER_STATE_AIR:
            switch (self->subState) {
            case PLAYER_SUBSTATE_LEAP_TO_TARGET:
            case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
            case PLAYER_SUBSTATE_LEAP_TO_RAIL:
            case PLAYER_SUBSTATE_LEAP_TO_CURVE:
            case PLAYER_SUBSTATE_LEAP_TO_POINT:
            case PLAYER_SUBSTATE_LEAP_TO_HOOK:
            case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
                return 1;
            }
            // fall through
        case PLAYER_STATE_STRAFE:
        default:
            return self->state == PLAYER_STATE_SCRIPTED || IsPadSelectFlagHeld(self->world);
        case PLAYER_STATE_SWING:
        case PLAYER_STATE_CLIMB:
        case PLAYER_STATE_LEDGE_HANG:
            return 1;
        }
    }
    if (self->state == PLAYER_STATE_HURT || self->state == PLAYER_STATE_SCRIPTED || self->pulseActive ||
        (g_buttonCodeFlags & BUTTON_CODE_FLAG_INVINCIBLE) || IsPadSelectFlagHeld(self->world)) {
        return 1;
    }
    return 0;
}

// The end of a death: Sly is dissolved and loses a life.
void FinishPlayerDeath(Player* self)
{
    SetObjectTreeCrossfadeRatio(self, 1.0f);
    LoseLife();
}

// A point of a ring in camera space, and its angle about the ring's center.
struct __attribute__((aligned(16))) RingEntry {
    Vec4 pos;
    f32 angle;
};

#define RING_ENTRY_CAPACITY 256

// Orders ring entries by their angle, for SortElements.
s32 CompareRingEntryAngles(RingEntry* a, RingEntry* b)
{
    if (a->angle < b->angle) {
        return -1;
    }
    return 1;
}

// Draws a ring around a set of parts as the camera sees them: the convex hull of the outline around
// each part, filled in every g_ringFillAngleStep radians, with a strip of each texture between two of
// the three rows, which stand off the hull by their own quadratics.
void DrawRingAroundAnchors(Vec4* middle, s32 outlineCount, Point2* outline, s32 anchorCount, RingAnchor* anchors,
                           RingParams* params, DeferredRequest* request)
{
    RingEntry entries[RING_ENTRY_CAPACITY];
    Vec4 point;
    Vec4 center;
    f32 lowest = F32_MAX;
    RingEntry* lowestEntry = NULL;
    s32 count = 0;
    s32 i;
    s32 next;
    RingEntry* entry;
    Vu0::Vec base;
    // The outline around each anchor, in camera space at the middle's depth.
    ProjectPointToCamera(g_camera, middle, &center);
    for (s32 j = 0; j < anchorCount; j++) {
        RingAnchor* anchor = &anchors[j];
        for (s32 k = 0; k < outlineCount; k++) {
            Point2* offset = &outline[k];
            Camera* camera = g_camera;
            f32 reach = anchor->scale;
            base = Vu0::Vec::Of(anchor->obj->worldPos);
            Vu0::Vec alongX = Vu0::Vec::Scalar(offset->x * reach);
            Vu0::Vec cameraX = Vu0::Vec::Of(camera->rotationMatrix.r[1]);
            Vu0::Vec alongY = Vu0::Vec::Scalar(offset->y * reach);
            Vu0::Vec cameraY = Vu0::Vec::Of(camera->rotationMatrix.r[2]);
            Vu0::V(point) = Vu0::MulAddX2(base, cameraX, alongX, cameraY, alongY);
            entry = &entries[count];
            ProjectPointToCamera(g_camera, &point, &entry->pos);
            count++;
            entry->pos.z = center.z;
            if (entry->pos.y < lowest) {
                lowest = entry->pos.y;
                lowestEntry = entry;
            }
        }
    }
    // The convex hull (a Graham scan): from the lowest point, the others by their angle about it.
    {
        RingEntry swap = *lowestEntry;
        *lowestEntry = entries[0];
        entries[0] = swap;
    }
    for (s32 j = 1; j < count; j++) {
        Vec4 fromLowest;
        entry = &entries[j];
        Vu0::V(fromLowest) = Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(entries[0].pos));
        entry->angle = ArctangentOfRatio(fromLowest.y, fromLowest.x);
    }
    SortElements(&entries[1], count - 1, sizeof(RingEntry), (ElementCompareFn)CompareRingEntryAngles);
    RingEntry* top = &entries[0];
    for (i = 0; i < count; i = next) {
        next = i + 1;
        entry = &entries[i];
        while (top >= &entries[2]) {
            Vu0::Vec edgeNormal = Vu0::Cross(Vu0::Sub(Vu0::Vec::Of(top[-1].pos), Vu0::Vec::Of(top[-2].pos)),
                                             Vu0::Vec::Of(g_unitZVector));
            if (Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(top[-2].pos)), edgeNormal)) < 0.0f) {
                break;
            }
            top--;
        }
        *top = *entry;
        top++;
    }
    count = top - entries;
    entries[count] = entries[0];
    // The center of the hull's bounds.
    Vec4 boundsMin;
    Vec4 boundsMax;
    boundsMin = boundsMax = center;
    for (i = count - 1; i >= 0; i--) {
        entry = &entries[i];
        Vu0::V(boundsMin) = Vu0::Min(Vu0::Vec::Of(boundsMin), Vu0::Vec::Of(entry->pos));
        Vu0::V(boundsMax) = Vu0::Max(Vu0::Vec::Of(boundsMax), Vu0::Vec::Of(entry->pos));
    }
    Vu0::V(center) = Vu0::MulXSum(Vu0::Vec::Of(boundsMin), Vu0::Vec::Scalar(0.5f), Vu0::Vec::Of(boundsMax),
                                  Vu0::Vec::Scalar(0.5f));
    // Points straight above and below the center.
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
            Vu0::V(entries[count++].pos) = Vu0::MulXSum(p0, s0, p1, s1);
        }
    }
    // All of them by their angle about the center, and the wide gaps filled along the hull's edges.
    for (i = count - 1; i >= 0; i--) {
        Vec4 fromCenter;
        entry = &entries[i];
        Vu0::V(fromCenter) = Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(center));
        entry->angle = WrapAngle(ArctangentOfRatio(fromCenter.y, fromCenter.x));
    }
    SortElements(entries, count, sizeof(RingEntry), (ElementCompareFn)CompareRingEntryAngles);
    entries[count] = entries[0];
    Vu0::Vec prev = Vu0::Vec::Of(entry[count].pos);
    f32 prevAngle = entry[count].angle;
    s32 down;
    for (i = count - 1; i >= 0; i = down) {
        down = i - 1;
        Vu0::Vec from;
        Vu0::Vec to;
        from = prev;
        to = Vu0::Vec::Of(entries[i].pos);
        prev = to;
        f32 fromAngle = prevAngle;
        prevAngle = entries[i].angle;
        s32 steps = (s32)(fabsf(WrapAngle(fromAngle - prevAngle)) / g_ringFillAngleStep);
        if (steps > 0) {
            for (i = 0; i < steps;) {
                i++;
                f32 fraction = (f32)i / (f32)(steps + 1);
                Vec4 fromCenter;
                entry = &entries[count++];
                Vu0::V(entry->pos) = Vu0::MulXSum(to, Vu0::Vec::Scalar(1.0f - fraction), from, Vu0::Vec::Scalar(fraction));
                Vu0::V(fromCenter) = Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(center));
                entry->angle = ArctangentOfRatio(fromCenter.y, fromCenter.x);
            }
        }
    }
    SortElements(entries, count, sizeof(RingEntry), (ElementCompareFn)CompareRingEntryAngles);
    entries[count] = entries[0];
    VertexBatch batch;
    BeginDmaTag(&g_vifPacketWriter);
    SetVertexBatchTransform(&batch, &g_zeroVector, &g_identityMatrix);
    RingRadius rows[RING_ROW_COUNT];
    s32 row;
    for (row = 0; row < RING_ROW_COUNT; row++) {
        rows[row] = params->rows[row].shape;
        rows[row].x /= center.z;
        rows[row].z *= center.z;
    }
    for (s32 strip = 0; strip < RING_STRIP_COUNT; strip++) {
        Material* texture = params->textures[strip];
        if (!texture) {
            continue;
        }
        f32 prev = -PI;
        SetVertexBatchMaterial(&batch, texture);
        f32 scroll = WrapModulo(g_gameClock.time * params->rate, 1.0f);
        for (i = 0; i <= count; i = next) {
            Vec4 fromCenter;
            Point2 texCoord;
            next = i + 1;
            entry = &entries[i];
            Vu0::V(fromCenter) = Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(center));
            f32 angle = entry->angle;
            while (angle < prev) {
                angle += 2.0f * PI;
            }
            prev = angle;
            switch (params->mode) {
            case RING_TEXTURE_AROUND:
            default:
                texCoord.x = scroll + params->uScale * angle * (1.0f / (2.0f * PI));
                break;
            case RING_TEXTURE_FROM_TOP:
                texCoord.x = scroll + params->uScale * fabsf(WrapAngle(angle - PI / 2.0f)) * (1.0f / (2.0f * PI));
                break;
            }
            for (row = strip; row <= strip + 1; row++) {
                texCoord.y = params->rows[row].v;
                f32 distance = Vu0::ToFpuFloat(Vu0::Length(Vu0::Vec::Of(fromCenter)));
                Vu0::Vec radiusScale =
                    Vu0::Vec::Scalar(((rows + row)->x + distance
                                      * ((rows + row)->y + distance * (rows + row)->z)) / distance);
                Vu0::V(point) = Vu0::MulAddX2(Vu0::Vec::Of(center), Vu0::Vec::Of(fromCenter),
                                              radiusScale, Vu0::Vec::Of(g_unitZVector),
                                              Vu0::Vec::LoadScalar(params->rows[row].lift));
                UnprojectCameraPoint(g_camera, (f32*)&point, &point);
                SetVertexTexCoord(&batch, &texCoord);
                RingColor color = params->rows[row].color;
                SetVertexColor(&batch, (const Rgba*)&color);
                SetVertexPosition(&batch, (Vec3*)&point);
                AddVertex(&batch, 0);
            }
        }
        FlushVertexBatch(&batch);
    }
    CloseDmaTag(&g_vifPacketWriter);
}

// The ring of a shocked Sly.
void DrawPlayerShockRing(DeferredRequest* request)
{
    Player* player = request->player;
    static RingParams params = {
        RING_TEXTURE_AROUND, 5.0f, 1.0f,
        {
            { { 0.0f, 0.0f, 0.0f }, 0.0f, 0.0f, RingColor(0x00000000) },
            { { 0.0f, 1.0f, 0.0f }, 0.5f, -100.0f, RingColor(0xFFFFFFFF) },
            { { 75.0f, 1.0f, 0.0f }, 1.0f, 0.0f, RingColor(0xFFFFFFFF) },
        },
    };
    params.textures[0] = NULL;
    params.textures[1] = FindMaterial(RING_TEXTURE_ELECTRIC);
    DrawRingAroundAnchors(&player->worldPos, RING_SEVEN_POINT_COUNT, g_ringSevenPoints, player->ringCount,
                          player->ringAnchors, &params, request);
}

// The ring of fire around a burned Sly.
void DrawPlayerBurnRing(DeferredRequest* request)
{
    Player* player = request->player;
    static RingParams params = {
        RING_TEXTURE_FROM_TOP, 5.0f, 0.5f,
        {
            { { 0.0f, 0.0f, 0.0f }, 0.0f, 100.0f, RingColor(0x80FFFFFF) },
            { { 0.0f, 0.5f, 0.0f }, 0.0f, 50.0f, RingColor(0x80FFFFFF) },
            { { 75.0f, 1.0f, 0.0f }, 1.0f, -100.0f, RingColor(0x80FFFFFF) },
        },
    };
    Material* texture = FindMaterial(RING_TEXTURE_FIRE);
    params.textures[1] = texture;
    params.textures[0] = texture;
    DrawRingAroundAnchors(&player->worldPos, RING_SEVEN_POINT_COUNT, g_ringSevenPoints, player->ringCount,
                          player->ringAnchors, &params, request);
}

// The ring of the Electric Roll, around the ball he rolls in.
void DrawPlayerElectricRollRing(DeferredRequest* request)
{
    Player* player = request->player;
    static RingParams params = {
        RING_TEXTURE_AROUND, 5.0f, 1.0f,
        {
            { { 0.0f, 0.0f, 0.0f }, 0.0f, 0.0f, RingColor(0x00000000) },
            { { 0.0f, 1.0f, 0.0f }, 0.5f, -100.0f, RingColor(0xFFFFFFFF) },
            { { 25.0f, 1.0f, 0.0f }, 1.0f, 0.0f, RingColor(0xFFFFFFFF) },
        },
    };
    RingAnchor anchor;
    params.textures[0] = NULL;
    params.textures[1] = FindMaterial(RING_TEXTURE_ELECTRIC);
    anchor.scale = 60.0f;
    anchor.obj = player;
    DrawRingAroundAnchors(&player->worldPos, RING_SEVENTEEN_POINT_COUNT, g_ringSeventeenPoints, 1, &anchor, &params, request);
}
