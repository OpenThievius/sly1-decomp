// SPDX-License-Identifier: CC0-1.0
// The bee (bee.h).
#include "common.h"
#include "controllable.h"
#include "path_curve_object.h"
#include "assist_controller.h"
#include "attack_kind.h"
#include "game_clock.h"
#include "effect_spawner.h"
#include "vu0.h"
#include "list_iter.h"
#include "bee.h"
#include "world.h"
#include "base_object.h"
#include "object_finder.h"
#include "object_link.h"
#include "value_range.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/curve_segment.h"
#include "functions/effect_spawner.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/bee.h"
#include "functions/placed_object.h"
#include "functions/climbable.h"
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/sound_system.h"
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "object_event.h"
#include "object_message.h"
#include "faded_transform.h"
#include "math_constants.h"
#include "level_data_ids.h"
#include "scalar_math.h"

// Its buzz, and the sound it makes when struck, which a caught rat makes too (RAT_SOUND_CAUGHT).
#define BEE_SOUND_LOOP 0x41
#define BEE_SOUND_STRUCK 0x3A
// The attacks its aim spot attracts: all that Sly makes up close.
#define BEE_ATTACK_MASK (ATTACK_KIND_CANE | ATTACK_KIND_JUMP_ATTACK | ATTACK_KIND_DIVE)
// The surface kind it reports while flying.
#define BEE_SURFACE_KIND_FLYING 11
// Flight: the most acceleration it steers with, the tick its flight time is a whole number of, the most
// acceleration along each axis at an arc's ends, its speed at a landing point and its upward speed
// leaving a perch.
#define BEE_MAX_STEER_ACCEL 3000.0f
#define BEE_TICKS_PER_SECOND 60.0f
#define BEE_TICK 0.016666668f
#define BEE_MAX_ARC_ACCEL 1500.0
#define BEE_LANDING_SPEED 50.0f
#define BEE_TAKEOFF_SPEED 400.0f
// A contact this long after a flight starts ends it.
#define BEE_CONTACT_GRACE 0.15f
// How long it stays struck.
#define BEE_STRUCK_TIME 2.0f
// How far below a perch point it looks for ground.
#define BEE_LANDING_DROP 500.0f
// How often a perched bee looks for its support.
#define BEE_SUPPORT_CHECK_INTERVAL 0.05f
// How far ahead in time Sly's approach is judged.
#define BEE_APPROACH_LOOKAHEAD 0.5f

static inline void StartBeeLoopSound(Bee* self)
{
    StartSoundEffect(BEE_SOUND_LOOP, &self->loopSound, self, NULL, 700.0f, 10.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
}

void InitBee(Bee* self)
{
    InitCollider(self);
    self->state = BEE_STATE_NONE;
    self->targetRadiusRange = g_beeTargetRadiusRange;
    self->targetHeightRange = g_beeTargetHeightRange;
    self->targetSpeedRange = g_beeTargetSpeedRange;
    self->targetClimbSpeedRange = g_beeTargetClimbSpeedRange;
    self->endFrameId = OBJECT_ID_NONE;
    self->landingCheckDelayRange = g_beeLandingCheckDelayRange;
    self->perchTimeRange = g_beePerchTimeRange;
    self->perchFrameDelayRange = g_beePerchFrameDelayRange;
    self->perchRestDelayRange = g_beePerchRestDelayRange;
    self->spawnIntervalRange = g_beeSpawnIntervalRange;
    self->frameStep = 1;
    self->coinDropCount = COIN_DROP_ASSISTED;
    AppendToList(&self->world->bees, self);
}

// Loads the bee and finds its frames. Only a buzzing bee stays in the world's list of bees.
void LoadBee(Bee* self, BufferedStream* stream)
{
    u32 i;
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_beeLoadLinks), g_beeLoadLinks);
    FindOrGroupTriggeredEffects(&self->hitEffect, self);
    for (i = 0; i < BEE_FLY_FRAME_CAPACITY; i++) {
        s32 id = i + BEE_FLY_FRAME_FIRST_ID;
        BaseObject* frame = FindDescendantById(self->world, id, self);
        if (!frame) {
            continue;
        }
        StartAndDetachObject(frame);
        if (self->mode == BEE_MODE_PERCH && self->endFrameId == id) {
            self->endFrame = self->flyFrameCount;
        }
        self->flyFrames[self->flyFrameCount++] = (PlacedObject*)frame;
    }
    if (self->mode == BEE_MODE_PERCH) {
        for (i = 0; i < BEE_PERCH_FRAME_CAPACITY; i++) {
            BaseObject* frame = FindDescendantById(self->world, i + BEE_PERCH_FRAME_FIRST_ID, self);
            if (frame) {
                StartAndDetachObject(frame);
                self->perchFrames[self->perchFrameCount++] = (PlacedObject*)frame;
            }
        }
    }
    if (self->mode != BEE_MODE_BUZZ && IsInList(&self->world->bees, self)) {
        RemoveFromList(&self->world->bees, self);
    }
}

// Copies the bee, keeping its own link in the world's list of bees.
void CopyBee(Bee* self, Bee* src)
{
    ListLink link = self->beeLink;
    CopyCollider(self, src);
    self->beeLink = link;
    if (self->mode == BEE_MODE_BUZZ) {
        StartBeeLoopSound(self);
    } else if (IsInList(&self->world->bees, self)) {
        RemoveFromList(&self->world->bees, self);
    }
}

// Silences a buzzing bee while it is frozen.
void SetBeeFrozen(Bee* self, s32 frozen)
{
    if (self->mode == BEE_MODE_BUZZ) {
        if (frozen != 0) {
            EndPlayingSound(self->loopSound, 0);
        } else {
            StartBeeLoopSound(self);
        }
    }
}

void StartBee(Bee* self)
{
    ResolveObjectLinks(self, ARRAY_COUNT(g_beeStartLinks), g_beeStartLinks);
    if (self->mode == BEE_MODE_PERCH) {
        self->nextLandingCheckTime = g_gameClock.time + self->landingCheckDelayRange.Random();
        self->nextSpawnTime = g_gameClock.time + self->spawnIntervalRange.Random();
    }
    SetBeeState(self, self->startState);
    StartPlacedObject(self);
    self->searchRadius = 2.0f * self->sphereRadius;
}

// Drives the bee each step: along its Hermite arc in flight, to a stop as it falls struck.
void StepBee(Bee* self, f32 dt)
{
    switch (self->state) {
    case BEE_STATE_FLY:
    case BEE_STATE_APPEAR:
    case BEE_STATE_LAND: {
        Vec4 pos;
        Vec4 vel;
        Vec4 accel;
        // The acceleration that brings its velocity to the arc's velocity one step ahead.
        f32 segmentTime = self->stateEnd + dt - g_gameClock.time;
        EvaluateHermiteVectorSegment(segmentTime, dt, 1.0f, &self->pos, &self->velocity, &self->targetPos,
                                     &self->targetVelocity, &pos, &vel, NULL);
        Vu0::Q(accel) = Vu0::Sub(Vu0::Q(vel), Vu0::Q(self->velocity));
        Vu0::Q(accel) = Vu0::MulX(Vu0::Q(accel), Vu0::Scalar(1.0f / dt));
        ClampVectorLength(&accel, &accel, BEE_MAX_STEER_ACCEL);
        AddColliderForce(self, &accel);
        // It faces along the arc and banks: up is the acceleration it feels, less gravity.
        Mat3 basis;
        Vec4 spin;
        Vu0::Q(accel) = Vu0::Sub(Vu0::Q(accel), Vu0::Q(self->gravity));
        BuildBasisFromXAndZHint(&vel, &accel, &basis);
        ApproachRotationWithRamp(&self->rot, &basis, &g_beeTurnRamp.ramp, dt, NULL, &spin);
        self->descriptor()->setSpin(self, &spin);
        break;
    }
    case BEE_STATE_STRUCK:
        AddColliderForce(self, &self->gravity);
        SteerColliderTowardPosition(self, NULL, NULL, &g_zeroVector, g_beeFallVelocityGains.gains, dt);
        SteerColliderTowardRotation(self, NULL, NULL, &g_zeroVector, g_beeFallSpinGains, dt);
        break;
    case BEE_STATE_PERCH:
        StepCollider(self, dt);
        break;
    }
}

// Moves the bee on when its state's time is up, and shows its next frame. A buzzing bee flies without
// a stop; one that perches now and then looks for a place to land, and once perched flies off when its
// support goes or Sly comes near.
void UpdateBee(Bee* self, f32 dt)
{
    UpdateCollider(self, dt);
    if (self->stateEnd <= g_gameClock.time) {
        s32 next = self->state;
        switch (next) {
        case BEE_STATE_FLY:
        case BEE_STATE_APPEAR:
            SetBeeState(self, BEE_STATE_NONE);
            next = BEE_STATE_FLY;
            break;
        case BEE_STATE_STRUCK:
            next = BEE_STATE_GONE;
            break;
        case BEE_STATE_LAND:
            next = ChooseBeeStateAfterLanding(self);
            break;
        case BEE_STATE_PERCH:
            next = BEE_STATE_FLY;
            break;
        }
        SetBeeState(self, next);
    }
    s32 state = self->state;
    switch (state) {
    case BEE_STATE_FLY:
    case BEE_STATE_APPEAR:
    case BEE_STATE_LAND: {
        switch (self->mode) {
        case BEE_MODE_BUZZ:
            if (!self->loopSound) {
                StartBeeLoopSound(self);
            }
            self->frame = (self->frame + 1) % self->flyFrameCount;
            break;
        case BEE_MODE_PERCH:
            if (state == BEE_STATE_FLY && self->nextLandingCheckTime <= g_gameClock.time) {
                Vec4 landingPoint;
                if (FindBeeLandingPoint(self, &landingPoint)) {
                    self->targetPos = landingPoint;
                    SetBeeState(self, BEE_STATE_LAND);
                } else {
                    self->nextLandingCheckTime = g_gameClock.time + self->landingCheckDelayRange.Random();
                }
            }
            // The flying frames run back and forth.
            if (self->nextFlyFrameTime <= g_gameClock.time && self->flyFrameCount >= 2) {
                self->frame += self->frameStep;
                if (self->frame >= self->flyFrameCount) {
                    self->frame = self->flyFrameCount - 2;
                    self->frameStep = -1;
                } else if (self->frame < 0) {
                    self->frame = 1;
                    self->frameStep = 1;
                }
                self->nextFlyFrameTime = g_gameClock.time + self->flyFrameInterval;
            }
            break;
        }
        // Touching anything ends the flight.
        if (g_gameClock.time - self->stateStart > BEE_CONTACT_GRACE) {
            for (ContactRow* row = self->contacts->head; row; row = row->next) {
                if (row->head) {
                    self->stateEnd = g_gameClock.time;
                    break;
                }
            }
        }
        break;
    }
    case BEE_STATE_PERCH:
        if (IsBeeUnsupported(self) || IsBeeScared(self)) {
            SetBeeState(self, BEE_STATE_FLY);
        } else if (self->nextPerchFrameTime <= g_gameClock.time) {
            self->frame = (self->frame + 1) % self->perchFrameCount;
            self->nextPerchFrameTime = g_gameClock.time;
            if (self->frame == 0) {
                self->nextPerchFrameTime += self->perchRestDelayRange.Random();
            } else {
                self->nextPerchFrameTime += self->perchFrameDelayRange.Random();
            }
        }
        break;
    }
    if (self->mode == BEE_MODE_PERCH && (self->state == BEE_STATE_FLY || self->state == BEE_STATE_LAND)) {
        EmitBeeEffect(self);
    }
}

// How far through its state the bee is, 0 to 1.
static inline f32 GetBeeStateFraction(Bee* self)
{
    return (g_gameTime - self->stateStart) / (self->stateEnd - self->stateStart);
}

// Draws the bee as the frame its state shows.
void DrawBee(Bee* self, Camera* camera, FadedTransform* transform)
{
    FadedTransform params;
    BuildPlacedObjectTransform(self, transform, &params);
    switch (self->state) {
    case BEE_STATE_STRUCK: {
        params.outerFade *= g_unitRange.Limit(EvaluateQuadratic(g_beeFadeOutCurve, GetBeeStateFraction(self)));
        self->struckObject->descriptor()->drawTree(self->struckObject, camera, &params);
        break;
    }
    case BEE_STATE_APPEAR: {
        params.outerFade *= g_unitRange.Limit(EvaluateQuadratic(g_beeFadeInCurve, GetBeeStateFraction(self)));
        self->flyFrames[self->frame]->descriptor()->drawTree(self->flyFrames[self->frame], camera, &params);
        break;
    }
    case BEE_STATE_PERCH: {
        self->perchFrames[self->frame]->descriptor()->drawTree(self->perchFrames[self->frame], camera, &params);
        break;
    }
    default: {
        s32 frame = self->frame;
        if (self->mode == BEE_MODE_PERCH && self->endFrameId != OBJECT_ID_NONE
            && 1.0f - self->endFrameShare < GetBeeStateFraction(self)) {
            frame = self->endFrame;
        }
        self->flyFrames[frame]->descriptor()->drawTree(self->flyFrames[frame], camera, &params);
        break;
    }
    }
}

// Any hit strikes the bee. It is knocked away if the event knocks, and its effects play where it was hit.
s32 HandleBeeObjectEvent(Bee* self, ObjectEvent* event)
{
    if (self->state != BEE_STATE_STRUCK) {
        SetBeeState(self, BEE_STATE_STRUCK);
        if ((event->eventFlags & OBJECT_EVENT_FLAG_KNOCK) != 0) {
            KnockCollider(self, event->strength, &event->pos, &event->velocity);
        }
        if (self->hitEffect) {
            ObjectMessage message;
            message.flags = SPAWN_MESSAGE_DIRECTION | SPAWN_MESSAGE_POINT;
            message.point = event->pos;
            message.direction = event->velocity;
            self->hitEffect->desc->receiveMessage(self->hitEffect, &message);
        }
    }
    return 1;
}

// Leaves the old state and enters the new one. A flight heads for a random point about its home (or
// the landing point) on the shortest arc, in whole ticks, that keeps within BEE_MAX_ARC_ACCEL.
void SetBeeState(Bee* self, s32 state)
{
    if (self->state == state) {
        return;
    }
    // Leave the old state.
    switch (self->state) {
    case BEE_STATE_FLY:
    case BEE_STATE_APPEAR:
    case BEE_STATE_LAND:
        self->surfaceKind = 0;
        break;
    case BEE_STATE_GONE:
        self->desc->addToParent(self);
        break;
    case BEE_STATE_PERCH:
        SetColliderAnchors(self, ANCHOR_FREE, NULL, ANCHOR_FREE, NULL);
        self->frame = 0;
        self->nextSpawnTime = g_gameClock.time + self->spawnIntervalRange.Random();
        break;
    }
    self->aimSpot->attackMask = BEE_ATTACK_MASK;
    self->stateEnd = g_gameClock.time;
    // Enter the new one.
    switch (state) {
    case BEE_STATE_FLY:
    case BEE_STATE_APPEAR:
    case BEE_STATE_LAND: {
        self->surfaceKind = BEE_SURFACE_KIND_FLYING;
        if (state != BEE_STATE_LAND) {
            f32 angle = RandomFloatInRange(-PI, PI);
            f32 radius = self->targetRadiusRange.Random();
            ComputePolarOffset(&self->targetPos, angle, radius, self->targetHeightRange.Random());
            Vu0::Q(self->targetPos) = Vu0::Add(Vu0::Q(self->targetPos), Vu0::Q(self->initialPos));
        }
        if (state == BEE_STATE_LAND) {
            u128 toTarget = Vu0::Sub(Vu0::Q(self->targetPos), Vu0::Q(self->pos));
            Vu0::Q(self->targetVelocity) = Vu0::MulX(Vu0::DivX(toTarget, Vu0::Length(toTarget)), Vu0::Scalar(BEE_LANDING_SPEED));
        } else {
            f32 angle = RandomFloatInRange(-PI, PI);
            f32 radius = self->targetSpeedRange.Random();
            ComputePolarOffset(&self->targetVelocity, angle, radius, self->targetClimbSpeedRange.Random());
        }
        // The arc's time, from its start and end positions and velocities along each axis.
        f32 curves[3][4];
        f32 duration;
        f32* startPos = &self->pos.x;
        f32* startVel = &self->velocity.x;
        f32* endPos = &self->targetPos.x;
        f32* endVel = &self->targetVelocity.x;
        for (s32 i = 0; i < 3; i++) {
            curves[i][0] = startPos[i];
            curves[i][1] = startVel[i];
            curves[i][2] = endPos[i];
            curves[i][3] = endVel[i];
        }
        FindShortestHermiteDuration(3, curves[0], BEE_MAX_ARC_ACCEL, curves[1], BEE_MAX_ARC_ACCEL, curves[2], BEE_MAX_ARC_ACCEL, &duration);
        duration = (f32)((s32)(duration * BEE_TICKS_PER_SECOND) + 1) * BEE_TICK;
        self->stateEnd += duration;
        if (self->state == BEE_STATE_PERCH && state == BEE_STATE_FLY) {
            SetPlacedObjectVelocityFromFloats(self, self->targetVelocity.x, self->targetVelocity.y, BEE_TAKEOFF_SPEED);
            self->nextLandingCheckTime = g_gameClock.time + self->landingCheckDelayRange.Random();
        }
        break;
    }
    case BEE_STATE_STRUCK:
        StartSoundEffect(BEE_SOUND_STRUCK, NULL, NULL, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        DropRewardPickups(&g_assistController, &self->worldPos, self->coinDropCount, self->coinDropSkipsAssist);
        self->stateEnd += BEE_STRUCK_TIME;
        break;
    case BEE_STATE_GONE:
        self->desc->removeFromParent(self);
        self->state = state;
        self->stateStart = g_gameClock.time;
        return;
    case BEE_STATE_PERCH: {
        Mat3 upright;
        RotateMatrixUpright(&self->worldRot, NULL, &upright);
        self->descriptor()->setRotation(self, &upright);
        self->descriptor()->setVelocity(self, &g_zeroVector);
        self->descriptor()->setSpin(self, &g_zeroVector);
        SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
        self->frame = 0;
        self->nextPerchFrameTime = g_gameClock.time + self->perchFrameDelayRange.Random();
        self->lastSupportCheckTime = g_gameClock.time;
        self->stateEnd += self->perchTimeRange.Random();
        break;
    }
    }
    self->state = state;
    self->stateStart = g_gameClock.time;
}

// Now and then has the bee's effect spawner emit behind it.
void EmitBeeEffect(Bee* self)
{
    ObjectMessage message;
    if (self->spawner && self->nextSpawnTime <= g_gameClock.time) {
        message.flags = SPAWN_MESSAGE_DIRECTION | SPAWN_MESSAGE_POINT;
        if (self->spawnPoint) {
            ConvertPositionToWorld(self->spawnPoint, &message.point);
        } else {
            message.point = self->worldPos;
        }
        Vu0::Q(message.direction) = Vu0::MulX(Vu0::Q(self->velocity), Vu0::Scalar(-1.0f));
        message.direction.z = 0.0f;
        self->spawner->desc->receiveMessage(self->spawner, &message);
        self->nextSpawnTime = g_gameClock.time + self->spawnIntervalRange.Random();
    }
}

// Finds a place to land: the ground within BEE_LANDING_DROP below the nearest point of the world's
// perch curves. Returns whether there is one.
s32 FindBeeLandingPoint(Bee* self, Vec4* landingPoint)
{
    ListFrame frame;
    Vec4 hit;
    f32 best = F32_MAX;
    for (PerchCurve* entry = (PerchCurve*)self->world->perchCurves.head; entry; entry = (PerchCurve*)entry->link.next) {
        Vec4 from;
        Vec4 nearest;
        TransformPointBetweenFrames(NULL, entry->parent, &self->worldPos, &from);
        PathCurve* curve = entry->curve;
        if (curve->vt->findNearestPoint) {
            curve->vt->findNearestPoint(curve, &from, NULL, &nearest, NULL, NULL, NULL);
        }
        f32 distance = Vu0::Distance(from, nearest);
        if (distance < best) {
            best = distance;
            TransformPointBetweenFrames(entry->parent, NULL, &nearest, &hit);
        }
    }
    if (best < F32_MAX) {
        ColliderSpan span;
        Vec4 below;
        s32 count;
        Collider** list;
        PushBackMemoryMark();
        GatherCollidersInSphere(self->world, self, BEE_LANDING_DROP, &hit, NULL, NULL, &count, &list);
        below = hit;
        below.z -= BEE_LANDING_DROP;
        Collider* ground = FindFirstColliderOnSegment(0, &hit, &below, count, list, &span);
        PopBackMemoryMark();
        if (ground) {
            *landingPoint = span.point[0];
            return 1;
        }
    }
    return 0;
}

// Picks the state after a landing flight: perched when it got near the landing point, flying again
// when something stopped it short, else another try at the landing.
s32 ChooseBeeStateAfterLanding(Bee* self)
{
    s32 touching = 0;
    for (ContactRow* row = self->contacts->head; row; row = row->next) {
        if (row->head) {
            touching = 1;
            break;
        }
    }
    s32 next;
    if (Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->targetPos)))) < self->searchRadius) {
        next = BEE_STATE_PERCH;
    } else if (touching) {
        next = BEE_STATE_FLY;
        self->nextLandingCheckTime = g_gameTime + self->landingCheckDelayRange.Random();
    } else {
        SetBeeState(self, BEE_STATE_NONE);
        next = BEE_STATE_LAND;
    }
    return next;
}

// The squared length of vec.
static inline f32 LengthSquared(u128 vec)
{
    return Vu0::ToFpuFloat(Vu0::Dot(vec, vec));
}

// Whether Sly (or what he controls) will soon be within the bee's scare distance.
s32 IsBeeScared(Bee* self)
{
    Vec4 point;
    PlacedObject* active = GetActiveControllable();
    if (active) {
        Vu0::Vec pos = Vu0::Vec::Of(active->worldPos);
        Vu0::Q(point) = Vu0::MulAddX(pos.q, Vu0::Q(active->velocity), Vu0::Scalar(BEE_APPROACH_LOOKAHEAD));
        s32 near = LengthSquared(Vu0::Sub(Vu0::Q(point), Vu0::Q(self->worldPos))) < self->scareDistance * self->scareDistance;
        if (near) {
            return 1;
        }
    }
    return 0;
}

// Whether a collider can hold a bee up: one that takes contacts, is not hidden and is not part of the bee.
s32 IsBeeGroundCandidate(void* bee, Collider* candidate)
{
    if ((candidate->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) || candidate->root == ((Bee*)bee)->root) {
        return 0;
    }
    return !(candidate->flags & PLACED_FLAG_HIDDEN);
}

// Whether nothing solid lies within searchRadius below the perched bee. Looks only every
// BEE_SUPPORT_CHECK_INTERVAL seconds, and returns 0 in between.
s32 IsBeeUnsupported(Bee* self)
{
    if (g_gameClock.time - self->lastSupportCheckTime < BEE_SUPPORT_CHECK_INTERVAL) {
        return 0;
    }
    PushBackMemoryMark();
    Vec4 below;
    s32 count;
    Collider** list;
    GatherCollidersInSphere(self->world, NULL, self->searchRadius, &self->worldPos, IsBeeGroundCandidate, self, &count, &list);
    below = self->worldPos;
    below.z -= self->searchRadius;
    Collider* ground = FindFirstColliderOnSegment(0, &self->worldPos, &below, count, list, NULL);
    PopBackMemoryMark();
    self->lastSupportCheckTime = g_gameClock.time;
    return ground == NULL;
}

ValueRange g_beeTargetRadiusRange = { 200.0f, 200.0f };
ValueRange g_beeTargetHeightRange = { 100.0f, 100.0f };
ValueRange g_beeTargetSpeedRange = { 500.0f, 800.0f };
ValueRange g_beeTargetClimbSpeedRange = { -300.0f, 300.0f };
ValueRange g_beeLandingCheckDelayRange = { 15.0f, 60.0f };
ValueRange g_beePerchTimeRange = { 30.0f, 120.0f };
ValueRange g_beePerchFrameDelayRange = { 0.05f, 0.2f };
ValueRange g_beePerchRestDelayRange = { 0.1f, 0.8f };
ValueRange g_beeSpawnIntervalRange = { 5.0f, 15.0f };
ObjectLink g_beeLoadLinks[2] = {
    { 0, BEE_STRUCK_MODEL_ID, offsetof(Bee, struckObject) },
    { OBJECT_LINK_OPTIONAL, BEE_TRAIL_SPAWNER_ID, offsetof(Bee, spawner) }
};
ObjectLink g_beeStartLinks[2] = {
    { OBJECT_LINK_NO_START, BEE_AIM_SPOT_ID, offsetof(Bee, aimSpot) },
    { OBJECT_LINK_OPTIONAL, BEE_TRAIL_POINT_ID, offsetof(Bee, spawnPoint) }
};
RampProfile g_beeTurnRamp = { 7.0f, 1.0f, 0.25f, 0.0f };
SpringGains g_beeFallVelocityGains = { { 0.0f, 0.25f, 0.00025f, 0.0f } };
f32 g_beeFallSpinGains[] = { 0.0f, 0.25f, 0.025f, 0.0f };
f32 g_beeFadeOutCurve[] = { 1.0f, 1.5f, -2.5f, 0.0f };
f32 g_beeFadeInCurve[] = { 0.0f, 2.0f, 0.0f, 0.0f };
