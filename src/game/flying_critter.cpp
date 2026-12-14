// SPDX-License-Identifier: CC0-1.0
// The flying critter (class 0x40) [inference: a small flying creature, from what it does]: its
// set-up, load, copy, start, step, update, draw, events, states and the ground and support tests.
// Its constants (ranges, link tables and vectors) are read by its functions only. The name is ours,
// after its role.
#include "common.h"
#include "path_curve_object.h"
#include "assist_controller.h"
#include "game_clock.h"
#include "asm_functions.h"
#include "effect_spawner.h"
#include "vu0.h"
#include "system.h"
#include "effect_owner.h"
#include "effect.h"
#include "shapes.h"
#include "active_set_solver.h"
#include "list_iter.h"
#include "transform_object.h"
#include "object_group.h"
#include "cursor_animator.h"
#include "flying_critter.h"
#include "flashlight_beam.h"
#include "world.h"
#include "globals.h"
#include "deferred_request.h"
#include "color_fade.h"
#include "base_object.h"
#include "packet_writer.h"
#include "font.h"
#include "render_frame.h"
#include "text_reader.h"
#include "text_box_layout.h"
#include "scope_marker.h"
#include "vu0.h"
#include "object_finder.h"
#include "object_link.h"
#include "value_range.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/curve_segment.h"
#include "functions/effect_spawner.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/flying_critter.h"
#include "functions/placed_object.h"
#include "functions/climbable.h"
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/sound_system.h"
#include "functions/switched_collider.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "delayed_message.h"
#include "object_event.h"
#include "object_message.h"
#include "scaled_transform.h"
#include "math_constants.h"

// The ids of the objects it shows: up to 16 flying ones and, in perch mode, 8 perched ones.
#define CRITTER_FLY_OBJECT_ID_FIRST 0x23C
#define CRITTER_FLY_OBJECT_COUNT 16
#define CRITTER_PERCH_OBJECT_ID_FIRST 0x24D
#define CRITTER_PERCH_OBJECT_COUNT 8
// Its sounds: the loop it flies with in loop mode, and the one it makes when struck (the sound
// the rat makes when caught, RAT_SOUND_CAUGHT).
#define CRITTER_SOUND_LOOP 0x41
#define CRITTER_SOUND_STRUCK 0x3A
// The spawn message it sends (HandleSpawnMessage): a point (vb) and a direction (va), as the rat's.
#define CRITTER_SPAWN_FLAGS (SPAWN_MESSAGE_DIRECTION | SPAWN_MESSAGE_POINT)
// The surface kind it reports while flying.
#define CRITTER_SURFACE_KIND_FLYING 11
// maskedObject's visibility mask on every change of state.
#define CRITTER_MASKED_VISIBILITY 14
// Flight: the most force it steers with, the ticks its flight time is whole numbers of, the
// curve limit of its arc, its speed at a landing point and the upward speed it leaves a perch
// with.
#define CRITTER_MAX_STEER_FORCE 3000.0f
#define CRITTER_TICKS_PER_SECOND 60.0f
#define CRITTER_TICK 0.0166666675f
#define CRITTER_ARC_LIMIT 1500.0
#define CRITTER_LANDING_SPEED 50.0f
#define CRITTER_TAKEOFF_SPEED 400.0f
// A contact this long after a flight starts ends it.
#define CRITTER_CONTACT_GRACE 0.15f
// How long it stays struck.
#define CRITTER_STRUCK_TIME 2.0f
// How far below a perch point it looks for ground.
#define CRITTER_LANDING_DROP 500.0f
// How often a perched critter looks for its support.
#define CRITTER_SUPPORT_LOOK_INTERVAL 0.05f
// The active collider's velocity is looked ahead by this many seconds.
#define CRITTER_APPROACH_LOOKAHEAD 0.5f

// The file's data, defined at its end.
extern PackedFloatPair g_critterTargetRadiusRange;
extern PackedFloatPair g_critterTargetHeightRange;
extern PackedFloatPair g_critterTangentRadiusRange;
extern PackedFloatPair g_critterTangentHeightRange;
extern PackedFloatPair g_critterCheckDelayRange;
extern PackedFloatPair g_critterHoldExtraRange;
extern PackedFloatPair g_critterAdvanceDelayRange;
extern PackedFloatPair g_critterWrapDelayRange;
extern PackedFloatPair g_critterMessageIntervalRange;
extern f32 g_critterRotationRamp[6];
extern f32 g_critterFallPositionSteer[4];
extern f32 g_critterFallRotationSteer[4];
extern f32 g_critterFadeOutCurve[4];
extern f32 g_critterFadeInCurve[4];

// Starts the loop it flies with, at the critter, keeping its handle.
static inline void StartFlyingCritterLoopSound(FlyingCritter* self)
{
    StartSoundEffect(CRITTER_SOUND_LOOP, (PlayingSound**)&self->handle, self, NULL, 700.0f, 10.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
}

// Class 0x40's init method: initializes the collider part, sets no state, points the critter's
// random ranges (target and tangent radii and heights, check delay, hold, advance, wrap and message
// intervals) at their default tables, sets no swap kind, indexStep 1 and assisted coin drops, and
// adds itself to the world's list of critters (World::flyingCritters, which nothing reads).
void InitFlyingCritter(FlyingCritter* self)
{
    InitCollider(self);
    self->state = FLYING_CRITTER_STATE_NONE;
    self->targetRadiusRange.pk = g_critterTargetRadiusRange;
    self->targetHeightRange.pk = g_critterTargetHeightRange;
    self->tangentRadiusRange.pk = g_critterTangentRadiusRange;
    self->tangentHeightRange.pk = g_critterTangentHeightRange;
    self->swapKind = -1;
    self->checkDelay.pk = g_critterCheckDelayRange;
    self->holdExtraRange.pk = g_critterHoldExtraRange;
    self->advanceDelayRange.pk = g_critterAdvanceDelayRange;
    self->wrapDelayRange.pk = g_critterWrapDelayRange;
    self->messageIntervalRange.pk = g_critterMessageIntervalRange;
    self->indexStep = 1;
    self->coinDropCount = COIN_DROP_ASSISTED;
    AppendToList(&self->world->flyingCritters, self);
}

// The load method: loads the collider, resolves its links and group, then finds its flying objects
// (ids 0x23C to 0x24B), starting each and adding it to objs (remembering, in perch mode, the index
// of the swap kind). In perch mode it also gathers its eight perched objects (ids 0x24D to 0x254);
// in any mode but loop it leaves the world's list of critters.
void LoadFlyingCritter(FlyingCritter* self, void* stream)
{
    u32 i;
    LoadCollider(self, (BufferedStream*)stream);
    ResolveObjectLinks(self, 2, g_flyingCritterLoadLinks);
    FindOrBuildMemberGroup((void**)&self->group, self);
    for (i = 0; i < CRITTER_FLY_OBJECT_COUNT; i++) {
        s32 kind = i + CRITTER_FLY_OBJECT_ID_FIRST;
        BaseObject* object = FindDescendantById(self->world, kind, self);
        if (!object)
            continue;
        StartAndDetachObject(object);
        if (self->mode == FLYING_CRITTER_MODE_PERCH) {
            if (self->swapKind == kind)
                self->swapIndex = self->count;
        }
        self->objs[self->count++] = (PlacedObject*)object;
    }
    if (self->mode == FLYING_CRITTER_MODE_PERCH) {
        for (i = 0; i < CRITTER_PERCH_OBJECT_COUNT; i++) {
            BaseObject* object = FindDescendantById(self->world, i + CRITTER_PERCH_OBJECT_ID_FIRST, self);
            if (object) {
                StartAndDetachObject(object);
                self->altObjects[self->altCount++] = (PlacedObject*)object;
            }
        }
    }
    if (self->mode != FLYING_CRITTER_MODE_LOOP) {
        if (IsInList(&self->world->flyingCritters, self))
            RemoveFromList(&self->world->flyingCritters, self);
    }
}

// The copy method: copies the collider, keeping the critter's own link in the world's list of
// critters, then restarts its loop sound in loop mode or, in other modes, leaves that list.
void CopyFlyingCritter(FlyingCritter* self, FlyingCritter* src)
{
    PackedFloatPair link = self->critterLink;
    CopyCollider(self, src);
    self->critterLink = link;
    if (self->mode == FLYING_CRITTER_MODE_LOOP) {
        StartFlyingCritterLoopSound(self);
    } else {
        if (IsInList(&self->world->flyingCritters, self) != 0) {
            RemoveFromList(&self->world->flyingCritters, self);
        }
    }
}

// The freeze method: in loop mode, stops the critter's loop
// sound when stop is set and starts it otherwise.
void SetFlyingCritterHandle(FlyingCritter* self, s32 stop)
{
    if (self->mode == FLYING_CRITTER_MODE_LOOP) {
        if (stop != 0) {
            StopSoundRecord(self->handle, 0);
        } else {
            StartFlyingCritterLoopSound(self);
        }
    }
}

// The start method: resolves the critter's links; in perch mode draws its first ground check and
// message times from their random ranges; enters its start state, starts it as a placed object and
// sets searchRadius to twice its radius.
void StartFlyingCritter(FlyingCritter* self)
{
    ResolveObjectLinks(self, 2, g_flyingCritterStartLinks);
    if (self->mode == FLYING_CRITTER_MODE_PERCH) {
        self->nextCheckTime = g_gameClock.time + RandomFloatInRange(self->checkDelay.a, self->checkDelay.b);
        self->nextMessageTime = g_gameClock.time + RandomFloatInRange(self->messageIntervalRange.a, self->messageIntervalRange.b);
    }
    SetFlyingCritterState(self, self->startState);
    StartPlacedObject(self);
    self->searchRadius = self->sphereRadius + self->sphereRadius;
}

// The critter's forces each step: flying (FLY, APPEAR, LAND) it follows a Hermite arc to its
// target, banking into the turn; struck it falls and is steered to a stop; perched it takes the
// plain collider step.
void StepFlyingCritter(FlyingCritter* self, f32 dt)
{
    switch (self->state) {
    case FLYING_CRITTER_STATE_FLY:
    case FLYING_CRITTER_STATE_APPEAR:
    case FLYING_CRITTER_STATE_LAND: {
        Vec4 pos;
        Vec4 vel;
        Vec4 accel;
        Vec4 spin;
        Mat3 basis;
        // The force that brings its velocity to the arc's one step on
        f32 segmentTime = self->stateEnd + dt - g_gameClock.time;
        EvaluateHermiteVectorSegment(segmentTime, dt, 1.0f, &self->pos, &self->velocity, &self->targetPos, &self->targetVelocity, &pos, &vel, NULL);
        Vu0::Q(accel) = Vu0::Sub(Vu0::Q(vel), Vu0::Q(self->velocity));
        *(u128*)&spin = Vu0::FromFloat(1.0f / dt);
        Vu0::Q(accel) = Vu0::MulX(Vu0::Q(accel), *(u128*)&spin);
        ClampVectorLength(&accel, &accel, CRITTER_MAX_STEER_FORCE);
        AddColliderForce(self, &accel);
        // Bank: face along the arc with the felt acceleration (less gravity) as up
        Vu0::Q(accel) = Vu0::Sub(Vu0::Q(accel), Vu0::Q(self->gravity));
        BuildBasisFromXAndZHint(&vel, &accel, &basis);
        ApproachRotationWithRamp(&self->rot, &basis, (RampProfile*)g_critterRotationRamp, dt, NULL, &spin);
        self->desc02()->setSpin(self, &spin);
        break;
    }
    case FLYING_CRITTER_STATE_STRUCK:
        AddColliderForce(self, &self->gravity);
        SteerColliderTowardPosition(self, NULL, NULL, &g_zeroVector, g_critterFallPositionSteer, dt);
        SteerColliderTowardRotation(self, NULL, NULL, &g_zeroVector, g_critterFallRotationSteer, dt);
        break;
    case FLYING_CRITTER_STATE_PERCH:
        StepCollider(self, dt);
        break;
    }
}

// The update method, each frame. When the state's time is up it moves on (struck to gone, landing
// to the state ChooseFlyingCritterNextState picks, perched to flying, a flight to a new flight).
// Flying, loop mode keeps its sound going and shows its objects in turn each frame, perch mode now
// and then (every 15 to 60 s) looks for a place to land and steps its objects back and forth; a
// contact once the flight is 0.15 s old ends it. Perched, it flies off when its support goes or
// the active collider comes near, and otherwise steps through its perched objects on random
// delays. In perch mode, flying or landing, it asks its effect spawner to emit behind it now and
// then (SendFlyingCritterMessage).
void UpdateFlyingCritter(FlyingCritter* self, f32 dt)
{
    UpdateCollider(self, dt);
    // The state's time is up: move on.
    if (self->stateEnd <= g_gameClock.time) {
        s32 next = self->state;
        switch (next) {
        case FLYING_CRITTER_STATE_FLY:
        case FLYING_CRITTER_STATE_APPEAR:
            SetFlyingCritterState(self, FLYING_CRITTER_STATE_NONE);
            next = FLYING_CRITTER_STATE_FLY;
            break;
        case FLYING_CRITTER_STATE_STRUCK:
            next = FLYING_CRITTER_STATE_GONE;
            break;
        case FLYING_CRITTER_STATE_LAND:
            next = ChooseFlyingCritterNextState(self);
            break;
        case FLYING_CRITTER_STATE_PERCH:
            next = FLYING_CRITTER_STATE_FLY;
            break;
        default:
            break;
        }
        SetFlyingCritterState(self, next);
    }
    s32 state = self->state;
    switch (state) {
    case FLYING_CRITTER_STATE_FLY:
    case FLYING_CRITTER_STATE_APPEAR:
    case FLYING_CRITTER_STATE_LAND: {
        switch (self->mode) {
        case FLYING_CRITTER_MODE_LOOP:
            if (self->handle == NULL) {
                StartFlyingCritterLoopSound(self);
            }
            self->index = (self->index + 1) % self->count;
            break;
        case FLYING_CRITTER_MODE_PERCH:
            // Now and then look for a place to land
            if (state == FLYING_CRITTER_STATE_FLY) {
                if (self->nextCheckTime <= g_gameClock.time) {
                    s128 groundPoint;
                    if (FindFlyingCritterLandingPoint(self, &groundPoint)) {
                        Vu0::Q(self->targetPos) = groundPoint;
                        SetFlyingCritterState(self, FLYING_CRITTER_STATE_LAND);
                    } else {
                        self->nextCheckTime = g_gameClock.time + RandomFloatInRange(self->checkDelay.a, self->checkDelay.b);
                    }
                }
            }
            // Step the shown object back and forth (0, 1 ... count-1, count-2 ... 0, 1 ...)
            if (self->nextStepTime <= g_gameClock.time) {
                s32 count = self->count;
                if (count >= 2) {
                    s32 stepped = self->index + self->indexStep;
                    self->index = stepped;
                    if (stepped >= count) {
                        self->index = count - 2;
                        self->indexStep = -1;
                    } else if (stepped < 0) {
                        self->index = 1;
                        self->indexStep = 1;
                    }
                    self->nextStepTime = g_gameClock.time + self->stepInterval;
                }
            }
            break;
        }
        // Touching anything ends the flight
        if (CRITTER_CONTACT_GRACE < g_gameClock.time - self->stateStart) {
            ContactRow* row = self->contacts->head;
            if (row != NULL) {
                for (; row != NULL; row = row->next) {
                    if (row->head != NULL) {
                        self->stateEnd = g_gameClock.time;
                        break;
                    }
                }
            }
        }
        break;
    }
    case FLYING_CRITTER_STATE_PERCH:
        if (IsFlyingCritterUnsupported(self) || IsActiveColliderNearFlyingCritter(self)) {
            SetFlyingCritterState(self, FLYING_CRITTER_STATE_FLY);
        } else if (self->nextAdvanceTime <= g_gameClock.time) {
            // The next perched object; back at the first, a longer wait
            s32 index = (self->index + 1) % self->altCount;
            self->index = index;
            self->nextAdvanceTime = g_gameClock.time;
            f32 delayLo, delayHi;
            if (index == 0) {
                delayLo = self->wrapDelayRange.a;
                delayHi = self->wrapDelayRange.b;
            } else {
                delayLo = self->advanceDelayRange.a;
                delayHi = self->advanceDelayRange.b;
            }
            self->nextAdvanceTime += RandomFloatInRange(delayLo, delayHi);
        }
        break;
    }
    if (self->mode == FLYING_CRITTER_MODE_PERCH) {
        s32 current = self->state;
        if (current == FLYING_CRITTER_STATE_FLY || current == FLYING_CRITTER_STATE_LAND) {
            SendFlyingCritterMessage(self);
        }
    }
}

// The curve's quadratic of the fraction of the state gone by, limited to the unit range: the
// fade DrawFlyingCritter multiplies the drawn object's alpha (outerFade) by.
static inline f32 EvaluateFlyingCritterStateCurve(FlyingCritter* self, const f32* curve)
{
    f32 fraction = (g_gameTime - self->stateStart) / (self->stateEnd - self->stateStart);
    f32 fade = curve[0] + fraction * (curve[1] + fraction * curve[2]);
    f32 lo = g_unitRange.lo;
    f32 hi = g_unitRange.hi;
    if (fade < lo) fade = lo;
    else if (hi < fade) fade = hi;
    return fade;
}

// The draw method: draws the critter as one of its objects, with its own placed transform. Struck it
// draws struckObject fading out along g_critterFadeOutCurve, appearing the shown object fading in
// along g_critterFadeInCurve, perched the shown perched object; otherwise the shown object, or, in
// perch mode in the last swapTail of the state, the swap kind's object.
void DrawFlyingCritter(FlyingCritter* self, void* camera, void* quads)
{
    ScaledTransform params;
    BuildPlacedObjectTransform(self, (Quad16*)quads, &params);
    switch (self->state) {
    case FLYING_CRITTER_STATE_STRUCK: {
        params.outerFade = params.outerFade * EvaluateFlyingCritterStateCurve(self, g_critterFadeOutCurve);
        self->struckObject->desc02()->applyTransform(self->struckObject, camera, &params);
        break;
    }
    case FLYING_CRITTER_STATE_APPEAR: {
        params.outerFade = params.outerFade * EvaluateFlyingCritterStateCurve(self, g_critterFadeInCurve);
        self->objs[self->index]->desc02()->applyTransform(self->objs[self->index], camera, &params);
        break;
    }
    case FLYING_CRITTER_STATE_PERCH: {
        self->altObjects[self->index]->desc02()->applyTransform(self->altObjects[self->index], camera, &params);
        break;
    }
    default: {
        s32 index = self->index;
        if (self->mode == FLYING_CRITTER_MODE_PERCH && self->swapKind != -1) {
            f32 fraction = (g_gameTime - self->stateStart) / (self->stateEnd - self->stateStart);
            if (1.0f - self->swapTail < fraction) index = self->swapIndex;
        }
        self->objs[index]->desc02()->applyTransform(self->objs[index], camera, &params);
        break;
    }
    }
}

// The event handler, when anything hits it: unless already struck, it is struck, pushed by the
// event's impulse when the event knocks, and sends its member group a spawn message with the
// event's position and velocity. Always returns 1.
s32 HandleFlyingCritterObjectEvent(FlyingCritter* self, ObjectEvent* event)
{
    if (self->state != FLYING_CRITTER_STATE_STRUCK) {
        SetFlyingCritterState(self, FLYING_CRITTER_STATE_STRUCK);
        if ((event->eventFlags & OBJECT_EVENT_FLAG_KNOCK) != 0) {
            ApplyColliderImpulseEvent(self, event->strength, &event->pos, &event->velocity);
        }
        if (self->group != NULL) {
            SlotMessage message;
            message.flags = CRITTER_SPAWN_FLAGS;
            message.vb = event->pos;
            message.va = event->velocity;
            self->group->desc->receiveMessage(self->group, &message);
        }
    }
    return 1;
}

// Leaves the old state (a flight stops reporting its surface, gone goes back to its parent, a
// perch drops its anchors and schedules the next message) and enters the new one. A flight
// heads for a random point about its home (or, landing, for the landing point at
// CRITTER_LANDING_SPEED) on a Hermite arc that ends after the fewest whole 1/60 s ticks that keep
// it within the curve limits; leaving a perch it jumps up. Struck plays its sound and drops its
// coins for 2 s; gone leaves its parent; perched sits upright and still for a random time.
void SetFlyingCritterState(FlyingCritter* self, s32 state)
{
    if (self->state == state) {
        return;
    }
    // Leave the old state.
    switch (self->state) {
    case FLYING_CRITTER_STATE_FLY:
    case FLYING_CRITTER_STATE_APPEAR:
    case FLYING_CRITTER_STATE_LAND:
        self->surfaceKind = 0;
        break;
    case FLYING_CRITTER_STATE_GONE:
        self->desc->addToParent(self);
        break;
    case FLYING_CRITTER_STATE_PERCH:
        SetColliderAnchors(self, 0, NULL, 0, NULL);
        self->index = 0;
        self->nextMessageTime = g_gameClock.time + RandomFloatInRange(self->messageIntervalRange.a, self->messageIntervalRange.b);
        break;
    }
    self->maskedObject->visibilityMask = CRITTER_MASKED_VISIBILITY;
    self->stateEnd = g_gameClock.time;
    // Enter the new one.
    switch (state) {
    case FLYING_CRITTER_STATE_FLY:
    case FLYING_CRITTER_STATE_APPEAR:
    case FLYING_CRITTER_STATE_LAND: {
        self->surfaceKind = CRITTER_SURFACE_KIND_FLYING;
        // The target, and the velocity there: a random point about its home and a random
        // velocity, each any heading with a radius and height from their ranges
        if (state != FLYING_CRITTER_STATE_LAND) {
            f32 angle = RandomFloatInRange(-PI, PI);
            f32 radius = RandomFloatInRange(self->targetRadiusRange.a, self->targetRadiusRange.b);
            ComputePolarOffset((Vec3*)&self->targetPos, angle, radius, RandomFloatInRange(self->targetHeightRange.a, self->targetHeightRange.b));
            Vu0::Q(self->targetPos) = Vu0::Add(Vu0::Q(self->targetPos), Vu0::Q(self->initialPos));
        }
        if (state == FLYING_CRITTER_STATE_LAND) {
            u128 toTarget = Vu0::Sub(Vu0::Q(self->targetPos), Vu0::Q(self->pos));
            Vu0::Q(self->targetVelocity) = Vu0::MulX(Vu0::DivX(toTarget, Vu0::Length(toTarget)), Vu0::Scalar(CRITTER_LANDING_SPEED));
        } else {
            f32 angle = RandomFloatInRange(-PI, PI);
            f32 radius = RandomFloatInRange(self->tangentRadiusRange.a, self->tangentRadiusRange.b);
            ComputePolarOffset((Vec3*)&self->targetVelocity, angle, radius, RandomFloatInRange(self->tangentHeightRange.a, self->tangentHeightRange.b));
        }
        // The arc's time: per axis its start and end positions and velocities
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
        FindEarliestTimeWithinCurveLimits(3, curves[0], CRITTER_ARC_LIMIT, curves[1], CRITTER_ARC_LIMIT, curves[2], CRITTER_ARC_LIMIT, &duration);
        duration = (f32)((s32)(duration * CRITTER_TICKS_PER_SECOND) + 1) * CRITTER_TICK;
        self->stateEnd += duration;
        // Leaving a perch: jump up, and look for the next landing place later
        if (self->state == FLYING_CRITTER_STATE_PERCH && state == FLYING_CRITTER_STATE_FLY) {
            SetPlacedObjectVelocityFromFloats(self, self->targetVelocity.x, self->targetVelocity.y, CRITTER_TAKEOFF_SPEED);
            self->nextCheckTime = g_gameClock.time + RandomFloatInRange(self->checkDelay.a, self->checkDelay.b);
        }
        break;
    }
    case FLYING_CRITTER_STATE_STRUCK:
        StartSoundEffect(CRITTER_SOUND_STRUCK, NULL, NULL, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        DropRewardPickups(&g_assistController, &self->worldPos, self->coinDropCount, self->coinDropKeepsCountdowns);
        self->stateEnd += CRITTER_STRUCK_TIME;
        break;
    case FLYING_CRITTER_STATE_GONE:
        self->desc->removeFromParent(self);
        self->state = state;
        self->stateStart = g_gameClock.time;
        return;
    case FLYING_CRITTER_STATE_PERCH: {
        Mat3 upright;
        RotateMatrixUpright(&self->worldRot, NULL, &upright);
        self->desc02()->setRotation(self, &upright);
        self->desc02()->setVelocity(self, &g_zeroVector);
        self->desc02()->setSpin(self, &g_zeroVector);
        SetColliderAnchors(self, 3, NULL, 3, NULL);
        self->index = 0;
        self->nextAdvanceTime = g_gameClock.time + RandomFloatInRange(self->advanceDelayRange.a, self->advanceDelayRange.b);
        self->lastLookTime = g_gameClock.time;
        self->stateEnd += RandomFloatInRange(self->holdExtraRange.a, self->holdExtraRange.b);
        break;
    }
    }
    self->state = state;
    self->stateStart = g_gameClock.time;
}

extern const f32 g_critterNoLandingDistance[2] = {F32_MAX, 0.0f};

// In perch mode while flying: when it has a receiver (an effect spawner, link 0x259) and the next
// message is due, sends it a spawn message with a point (messageSource's world position, or its
// own) and a direction (its velocity reversed and made horizontal), so the spawner emits behind
// it; then schedules the next message a random interval (messageIntervalRange, 5 to 15 s) later.
void SendFlyingCritterMessage(FlyingCritter* self)
{
    SlotMessage message;
    if (self->messageReceiver && self->nextMessageTime <= g_gameClock.time) {
        message.flags = CRITTER_SPAWN_FLAGS;
        if (self->messageSource)
            ConvertPositionToWorld(self->messageSource, &message.vb);
        else
            message.vb = self->worldPos;
        Vu0::Q(message.va) = Vu0::MulX(Vu0::Q(self->velocity), Vu0::Scalar(-1.0f));
        message.va.z = 0.0f;
        self->messageReceiver->desc->receiveMessage(self->messageReceiver, &message);
        self->nextMessageTime = g_gameClock.time + RandomFloatInRange(self->messageIntervalRange.a, self->messageIntervalRange.b);
    }
}

// Finds a landing place: the nearest point on the world's perch curves (each asked
// through its class's load method, in its own frame), then the ground within 500 below it; gives 1
// and the point, or 0.
s32 FindFlyingCritterLandingPoint(FlyingCritter* self, s128* groundPoint)
{
    ListFrame frame;
    Vec4 hit;
    f32 best = g_critterNoLandingDistance[0];
    for (PerchCurve* entry = (PerchCurve*)self->world->perchCurves.head; entry != NULL; entry = *(PerchCurve**)&entry->link) {
        Vec4 from;
        Vec4 nearest;
        TransformPointBetweenFrames(NULL, (PlacedObject*)entry->parent, &self->worldPos, &from);
        PathCurve* curve = entry->curve;
        if (curve->vt->findNearestPoint != NULL) {
            curve->vt->findNearestPoint(curve, &from, NULL, &nearest, NULL, NULL, NULL);
        }
        f32 distance = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(from), *(u128*)&nearest)));
        if (distance < best) {
            best = distance;
            TransformPointBetweenFrames((PlacedObject*)entry->parent, NULL, &nearest, &hit);
        }
    }
    if (best < g_critterNoLandingDistance[0]) {
        ColliderSpan span;
        Vec4 below;
        s32 count;
        Collider** list;
        PushBackMemoryMark();
        GatherCollidersInSphere(self->world, self, CRITTER_LANDING_DROP, &hit, NULL, NULL, &count, &list);
        below = hit;
        below.z = below.z - CRITTER_LANDING_DROP;
        Collider* ground = FindNearestSpanObject(0, &hit, &below, count, list, &span);
        PopBackMemoryMark();
        if (ground != NULL) {
            *groundPoint = Vu0::Q(span.q[0]);
            return 1;
        }
        return 0;
    }
    return 0;
}

// At the end of a landing flight, picks the next state: perched when it got within searchRadius
// of the landing point; flying again (with a new ground check time drawn) when something it
// touches stopped it short; otherwise it retries the landing (leaving the state first, so that
// the landing starts afresh).
s32 ChooseFlyingCritterNextState(FlyingCritter* self)
{
    s32 touching = 0;
    for (ContactRow* row = self->contacts->head; row != NULL; row = row->next) {
        if (row->head != NULL) {
            touching = 1;
            break;
        }
    }
    s32 next;
    if (Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->targetPos)))) < self->searchRadius) {
        next = FLYING_CRITTER_STATE_PERCH;
    } else if (touching) {
        next = FLYING_CRITTER_STATE_FLY;
        self->nextCheckTime = g_gameTime + RandomFloatInRange(self->checkDelay.a, self->checkDelay.b);
    } else {
        SetFlyingCritterState(self, FLYING_CRITTER_STATE_NONE);
        next = FLYING_CRITTER_STATE_LAND;
    }
    return next;
}

// The squared length of vec.
static inline f32 LengthSquared(u128 vec)
{
    return Vu0::ToFloatMoved(Vu0::Dot(vec, vec));
}

// Whether the active collider (the player) will soon be near: its point half a second ahead (its
// position plus half its velocity) is within triggerDistance of the critter.
s32 IsActiveColliderNearFlyingCritter(FlyingCritter* self)
{
    Vec4 point;
    PlacedObject* active = (PlacedObject*)GetActiveSwitchedCollider();
    if (active != NULL) {
        Vu0::Vec pos = Vu0::Vec::Of(active->worldPos);
        Vu0::Q(point) = Vu0::MulAddX(pos.q, Vu0::Q(active->velocity), Vu0::Scalar(CRITTER_APPROACH_LOOKAHEAD));
        s32 near = LengthSquared(Vu0::Sub(Vu0::Q(point), Vu0::Q(self->worldPos))) < self->triggerDistance * self->triggerDistance;
        if (near) {
            return 1;
        }
    }
    return 0;
}

// Filter for GatherCollidersInSphere: rejects a collider that takes no contacts of its own
// (COLLIDER_FLAG_PART_UNTOUCHABLE) or with the same root as the critter's, and otherwise accepts it
// when the low bit of its high flags is clear.
s32 IsCritterGroundCandidate(FlyingCritter* context, Collider* candidate)
{
    if ((candidate->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) || candidate->root == context->root) return 0;
    u64 highFlags = candidate->flagsHi;
    return ((s32)highFlags ^ 1) & 1;
}

// True when nothing solid lies below the perched critter: it gathers colliders within searchRadius
// and tests a segment from the position down by that radius. The test runs at most every 0.05 s;
// between runs it gives 0 (supported).
s32 IsFlyingCritterUnsupported(FlyingCritter* self)
{
    if (g_gameClock.time - self->lastLookTime < CRITTER_SUPPORT_LOOK_INTERVAL) {
        return 0;
    }
    PushBackMemoryMark();
    Vec4 below;
    s32 count;
    Collider** list;
    GatherCollidersInSphere(self->world, NULL, self->searchRadius, &self->worldPos, (s32 (*)(void*, Collider*))IsCritterGroundCandidate, self, &count, &list);
    below = self->worldPos;
    below.z = below.z - self->searchRadius;
    Collider* ground = FindNearestSpanObject(0, &self->worldPos, &below, count, list, NULL);
    PopBackMemoryMark();
    self->lastLookTime = g_gameClock.time;
    return ground == NULL;
}

// The file's data.
PackedFloatPair g_critterTargetRadiusRange = { 0x4348000043480000ULL };
PackedFloatPair g_critterTargetHeightRange = { 0x42C8000042C80000ULL };
PackedFloatPair g_critterTangentRadiusRange = { 0x4448000043FA0000ULL };
PackedFloatPair g_critterTangentHeightRange = { 0x43960000C3960000ULL };
PackedFloatPair g_critterCheckDelayRange = { 0x4270000041700000ULL };
PackedFloatPair g_critterHoldExtraRange = { 0x42F0000041F00000ULL };
PackedFloatPair g_critterAdvanceDelayRange = { 0x3E4CCCCD3D4CCCCDULL };
PackedFloatPair g_critterWrapDelayRange = { 0x3F4CCCCD3DCCCCCDULL };
PackedFloatPair g_critterMessageIntervalRange = { 0x4170000040A00000ULL };
ObjectLink g_flyingCritterLoadLinks[2] = { { 0, 0x256, offsetof(FlyingCritter, struckObject) }, { 2, 0x259, offsetof(FlyingCritter, messageReceiver) } };
ObjectLink g_flyingCritterStartLinks[2] = { { 4, 0x258, offsetof(FlyingCritter, maskedObject) }, { 2, 0x25A, offsetof(FlyingCritter, messageSource) } };
f32 g_critterRotationRamp[6] = { 7.0f, 1.0f, 0.25f, 0.0f, 0.0f, 0.0f };
f32 g_critterFallPositionSteer[4] = { 0.0f, 0.25f, 0.000250000012f, 0.0f };
f32 g_critterFallRotationSteer[4] = { 0.0f, 0.25f, 0.0250000004f, 0.0f };
f32 g_critterFadeOutCurve[4] = { 1.0f, 1.5f, -2.5f, 0.0f };
f32 g_critterFadeInCurve[4] = { 0.0f, 2.0f, 0.0f, 0.0f };
