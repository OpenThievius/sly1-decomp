// SPDX-License-Identifier: CC0-1.0
// The object cycler (class 0x40), 0x15AAE0 to 0x15C178 (its .rodata from 0x24A190, its .data
// from 0x262180): its set-up, load, copy, start, step, update, draw, events, states and the
// ground and support tests. Its edges are not proved by retail, only by the change of role:
// effect_spawner.cpp's scaling volume (class 0x60) before it and the fonts (font.cpp) after it.
// Its .rodata (four jump tables, a double and FLT_MAX) and .data (its ranges, link tables and
// vectors) sit between theirs in code order, read by its functions only, and fall on the
// alignment its own objects ask for, so the cut before could lie from 0x15AA50 to 0x15AAE0 and
// the one after from 0x15C0A0 to 0x15C178. The name is ours, after its role.
#include "common.h"
#include "assist_controller.h"
#include "game_clock.h"
#include "asm_functions.h"
#include "effect_spawner.h"
#include "vu0.h"
#include "asm_func.h"
#include "system.h"
#include "effect_owner.h"
#include "effect.h"
#include "shapes.h"
#include "active_set_solver.h"
#include "list_iter.h"
#include "transform_object.h"
#include "object_group.h"
#include "cursor_animator.h"
#include "object_cycler.h"
#include "scaling_volume.h"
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
#include "functions/object_cycler.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/sound_system.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/collider_span.h"
// A message held back by SendMessageAfterDelay (a slot of the world's pool at +0x1BD0, in its
// list at +0x1BDC, linked at +0x64): the receiver, the 0x50-byte message, the time it is due.
#include "delayed_message_body.h"
#include "object_event.h"
#include "object_message.h"
#include "cycler_draw_params.h"

// The ids of the objects it shows: up to 16 flying ones and, in perch mode, 8 perched ones.
#define CYCLER_FLY_OBJECT_ID_FIRST 0x23C
#define CYCLER_FLY_OBJECT_COUNT 16
#define CYCLER_PERCH_OBJECT_ID_FIRST 0x24D
#define CYCLER_PERCH_OBJECT_COUNT 8
// Its sounds: the loop it flies with in loop mode, and the one it makes when struck.
#define CYCLER_SOUND_LOOP 0x41
#define CYCLER_SOUND_STRUCK 0x3A
// The message kind it sends: a position (vb) and a velocity (va).
#define CYCLER_MESSAGE_KIND_POINT 6
// The surface kind it reports while flying.
#define CYCLER_SURFACE_KIND_FLYING 11
// maskedObject's visibility mask on every change of state.
#define CYCLER_MASKED_VISIBILITY 14
// Flight: the most force it steers with, the ticks its flight time is whole numbers of, the
// curve limit of its arc, its speed at a landing point and the upward speed it leaves a perch
// with.
#define CYCLER_MAX_STEER_FORCE 3000.0f
#define CYCLER_TICKS_PER_SECOND 60.0f
#define CYCLER_TICK 0.0166666675f
#define CYCLER_ARC_LIMIT 1500.0
#define CYCLER_LANDING_SPEED 50.0f
#define CYCLER_TAKEOFF_SPEED 400.0f
// A contact this long after a flight starts ends it.
#define CYCLER_CONTACT_GRACE 0.15f
// How long it stays struck.
#define CYCLER_STRUCK_TIME 2.0f
// How far below a perch point it looks for ground.
#define CYCLER_LANDING_DROP 500.0f
// How often a perched cycler looks for its support.
#define CYCLER_SUPPORT_LOOK_INTERVAL 0.05f
// The active collider's velocity is looked ahead by this many seconds.
#define CYCLER_APPROACH_LOOKAHEAD 0.5f
// The collider flag (bit 43) that keeps a collider from being ground to perch on.
#define CYCLER_NOT_GROUND_FLAG 0x80000000000ULL

struct GroundProbe {
    Vec4 below;
    s32 count;
    Collider** list;
};

struct GroundFilterContext { u8 pad[0x50]; s32 root; };
struct GroundCandidate { u8 pad0[0x50]; s32 root; u8 pad1[0x278]; u32 flagsHigh; u8 pad2[0x268]; u64 flags; };

typedef s32 (*ObjectFilterFn)(void* context, void* candidate);
typedef void (*ItemPointFn)(BaseObject* self, Vec4* in, s32 a, Vec4* out, s32 b, s32 c, s32 d);

// The file's .data, defined at its end.
extern PackedFloatPair g_cyclerTargetRadiusRange;
extern PackedFloatPair g_cyclerTargetHeightRange;
extern PackedFloatPair g_cyclerTangentRadiusRange;
extern PackedFloatPair g_cyclerTangentHeightRange;
extern PackedFloatPair g_cyclerCheckDelayRange;
extern PackedFloatPair g_cyclerHoldExtraRange;
extern PackedFloatPair g_cyclerAdvanceDelayRange;
extern PackedFloatPair g_cyclerWrapDelayRange;
extern PackedFloatPair g_cyclerMessageIntervalRange;
extern f32 g_cyclerRotationRamp[6];
extern f32 g_cyclerFallPositionSteer[4];
extern f32 g_cyclerFallRotationSteer[4];
extern f32 g_cyclerShrinkCurve[4];
extern f32 g_cyclerGrowCurve[4];

// Starts the loop it flies with, at the cycler, keeping its handle.
static inline void StartObjectCyclerLoopSound(ObjectCycler* self)
{
    StartSoundEffect(CYCLER_SOUND_LOOP, (PlayingSound**)&self->handle, self, 0, 700.0f, 10.0f, 1.0f, 0.0f, 0.0f, 0, 0);
}

// Slot 0 of class 0x40: initialises the collider part, sets no state, points the cycler's random
// ranges (target and tangent radii and heights, check delay, hold, advance, wrap and message
// intervals) at their default tables, sets no swap kind, indexStep 1 and assisted coin drops, and
// adds itself to the world's list of cyclers.
void InitObjectCycler(ObjectCycler* self)
{
    InitCollider(self);
    self->state = OBJECT_CYCLER_STATE_NONE;
    self->targetRadiusRange.pk = g_cyclerTargetRadiusRange;
    self->targetHeightRange.pk = g_cyclerTargetHeightRange;
    self->tangentRadiusRange.pk = g_cyclerTangentRadiusRange;
    self->tangentHeightRange.pk = g_cyclerTangentHeightRange;
    self->swapKind = -1;
    self->checkDelay.pk = g_cyclerCheckDelayRange;
    self->holdExtraRange.pk = g_cyclerHoldExtraRange;
    self->advanceDelayRange.pk = g_cyclerAdvanceDelayRange;
    self->wrapDelayRange.pk = g_cyclerWrapDelayRange;
    self->messageIntervalRange.pk = g_cyclerMessageIntervalRange;
    self->indexStep = 1;
    self->coinDropCount = COIN_DROP_ASSISTED;
    AppendToList(&self->world->objectCyclers, self);
}

// Slot 10: loads the collider, resolves its links and group, then finds its flying objects (ids
// 0x23C to 0x24B), starting each and adding it to objs (remembering, in perch mode, the index of
// the swap kind). In perch mode it also gathers its eight perched objects (ids 0x24D to 0x254);
// in any mode but loop it leaves the world's list of cyclers.
void LoadObjectCycler(ObjectCycler* self, void* stream)
{
    u32 i;
    LoadCollider(self, (BufferedStream*)stream);
    ResolveObjectLinks(self, 2, g_objectCyclerLoadLinks);
    FindOrBuildMemberGroup((void**)&self->group, self);
    for (i = 0; i < CYCLER_FLY_OBJECT_COUNT; i++) {
        s32 kind = i + CYCLER_FLY_OBJECT_ID_FIRST;
        BaseObject* object = FindFirstObjectByIdMode1(self->world, kind, self);
        if (!object)
            continue;
        ResolveAndStartObject(object);
        if (self->mode == OBJECT_CYCLER_MODE_PERCH) {
            if (self->swapKind == kind)
                self->swapIndex = self->count;
        }
        self->objs[self->count++] = (PlacedObject*)object;
    }
    if (self->mode == OBJECT_CYCLER_MODE_PERCH) {
        for (i = 0; i < CYCLER_PERCH_OBJECT_COUNT; i++) {
            BaseObject* object = FindFirstObjectByIdMode1(self->world, i + CYCLER_PERCH_OBJECT_ID_FIRST, self);
            if (object) {
                ResolveAndStartObject(object);
                self->altObjects[self->altCount++] = (PlacedObject*)object;
            }
        }
    }
    if (self->mode != OBJECT_CYCLER_MODE_LOOP) {
        if (IsInList(&self->world->objectCyclers, self))
            RemoveFromList(&self->world->objectCyclers, self);
    }
}

// Slot 9, the copy: copies the collider, keeping the cycler's own pair at 0x5DC, then restarts
// its loop sound in loop mode or, in other modes, leaves the world's list of cyclers.
void CopyObjectCycler(ObjectCycler* self, ObjectCycler* src)
{
    PackedFloatPair savedPair;
    savedPair = self->f5DC;
    CopyCollider(self, src);
    self->f5DC = savedPair;
    if (self->mode == OBJECT_CYCLER_MODE_LOOP) {
        StartObjectCyclerLoopSound(self);
    } else {
        if (IsInList(&self->world->objectCyclers, self) != 0) {
            RemoveFromList(&self->world->objectCyclers, self);
        }
    }
}

// Slot 20: in loop mode, stops the cycler's loop sound when stop is set and starts it otherwise.
void SetObjectCyclerHandle(ObjectCycler* self, s32 stop)
{
    if (self->mode == OBJECT_CYCLER_MODE_LOOP) {
        if (stop != 0) {
            StopSoundRecord((PlayingSound*)self->handle, 0);
        } else {
            StartObjectCyclerLoopSound(self);
        }
    }
}

// Slot 16: resolves the cycler's links; in perch mode draws its first ground check and message
// times from their random ranges; enters its start state, starts it as a placed object and sets
// searchRadius to twice its radius.
void StartObjectCycler(ObjectCycler* self)
{
    ResolveObjectLinks(self, 2, g_objectCyclerStartLinks);
    if (self->mode == OBJECT_CYCLER_MODE_PERCH) {
        f32 delay = RandomFloatInRange(self->checkDelay.a, self->checkDelay.b);
        self->nextCheckTime = g_gameClock.time + delay;
        delay = RandomFloatInRange(self->messageIntervalRange.a, self->messageIntervalRange.b);
        self->nextMessageTime = g_gameClock.time + delay;
    }
    SetObjectCyclerState(self, self->startState);
    StartPlacedObject(self);
    self->searchRadius = self->sphereRadius + self->sphereRadius;
}

// The cycler's forces each step: flying (FLY, APPEAR, LAND) it follows a Hermite arc to its
// target, banking into the turn; struck it falls and is steered to a stop; perched it takes the
// plain collider step. spin, the ramp's output, is read and written at its own address
// (*(u128*)&spin): through Vu0::Q its address stays in a saved register, where retail forms it
// again for each call.
void StepObjectCycler(ObjectCycler* self, f32 dt)
{
    switch (self->state) {
    case OBJECT_CYCLER_STATE_FLY:
    case OBJECT_CYCLER_STATE_APPEAR:
    case OBJECT_CYCLER_STATE_LAND: {
        Vec4 pos;
        Vec4 vel;
        Vec4 accel;
        Vec4 spin;
        Mat3 basis;
        // The force that brings its velocity to the arc's one step on
        f32 segmentTime = self->stateEnd + dt - g_gameClock.time;
        EvaluateHermiteVectorSegment(segmentTime, dt, 1.0f, &self->pos, &self->velocity, &self->targetPos, &self->targetVelocity, &pos, &vel, 0);
        Vu0::Q(accel) = Vu0::Sub(Vu0::Q(vel), Vu0::Q(self->velocity));
        *(u128*)&spin = Vu0::FromFloat(1.0f / dt);
        Vu0::Q(accel) = Vu0::MulX(Vu0::Q(accel), *(u128*)&spin);
        ClampVectorLength(&accel, &accel, CYCLER_MAX_STEER_FORCE);
        AddColliderForce(self, &accel);
        // Bank: face along the arc with the felt acceleration (less gravity) as up
        Vu0::Q(accel) = Vu0::Sub(Vu0::Q(accel), Vu0::Q(self->gravity));
        BuildBasisFromXAndZHint(&vel, &accel, &basis);
        ApproachRotationWithRamp(&self->rot, &basis, (RampProfile*)g_cyclerRotationRamp, dt, 0, &spin);
        self->desc02()->setSpin(self, &spin);
        break;
    }
    case OBJECT_CYCLER_STATE_STRUCK:
        AddColliderForce(self, &self->gravity);
        SteerColliderTowardPosition(self, 0, 0, (Vec4*)&g_zeroVector, g_cyclerFallPositionSteer, dt);
        SteerColliderTowardRotation(self, 0, 0, (Vec4*)&g_zeroVector, g_cyclerFallRotationSteer, dt);
        break;
    case OBJECT_CYCLER_STATE_PERCH:
        StepCollider(self, dt);
        break;
    }
}

// Slot 17, each frame. When the state's time is up it moves on (struck to gone, landing to the
// state ChooseObjectCyclerNextState picks, perched to flying, a flight to a new flight). Flying,
// loop mode keeps its sound going and shows its objects in turn each frame, perch mode now and
// then looks for a place to land and steps its objects back and forth; a contact once the flight
// is 0.15 s old ends it. Perched, it flies off when its support goes or the active collider comes
// near, and otherwise steps through its perched objects on random delays. In perch mode a
// flight sends its messages.
void UpdateObjectCycler(ObjectCycler* self, f32 dt)
{
    UpdateCollider(self, dt);
    // The state's time is up: move on.
    if (self->stateEnd <= g_gameClock.time) {
        s32 next = self->state;
        switch (next) {
        case OBJECT_CYCLER_STATE_FLY:
        case OBJECT_CYCLER_STATE_APPEAR:
            SetObjectCyclerState(self, OBJECT_CYCLER_STATE_NONE);
            next = OBJECT_CYCLER_STATE_FLY;
            break;
        case OBJECT_CYCLER_STATE_STRUCK:
            next = OBJECT_CYCLER_STATE_GONE;
            break;
        case OBJECT_CYCLER_STATE_LAND:
            next = ChooseObjectCyclerNextState(self);
            break;
        case OBJECT_CYCLER_STATE_PERCH:
            next = OBJECT_CYCLER_STATE_FLY;
            break;
        default:
            break;
        }
        SetObjectCyclerState(self, next);
    }
    s32 state = self->state;
    switch (state) {
    case OBJECT_CYCLER_STATE_FLY:
    case OBJECT_CYCLER_STATE_APPEAR:
    case OBJECT_CYCLER_STATE_LAND: {
        s32 mode = self->mode;
        switch (mode) {
        case OBJECT_CYCLER_MODE_LOOP:
            if (self->handle == 0) {
                StartObjectCyclerLoopSound(self);
            }
            self->index = (self->index + 1) % self->count;
            break;
        case OBJECT_CYCLER_MODE_PERCH:
            // Now and then look for a place to land
            if (state == OBJECT_CYCLER_STATE_FLY) {
                if (self->nextCheckTime <= g_gameClock.time) {
                    s128 groundPoint;
                    if (FindObjectCyclerGroundPoint(self, &groundPoint)) {
                        *(s128*)&self->targetPos = groundPoint;
                        SetObjectCyclerState(self, OBJECT_CYCLER_STATE_LAND);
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
        // Touching anything ends the flight (the rows walked here and in
        // ChooseObjectCyclerNextState: a shared helper compiles to other code in both)
        if (CYCLER_CONTACT_GRACE < g_gameClock.time - self->stateStart) {
            ContactRow* row = self->contacts->head;
            if (row != 0) {
                for (; row != 0; row = row->next) {
                    if (row->head != 0) {
                        self->stateEnd = g_gameClock.time;
                        break;
                    }
                }
            }
        }
        break;
    }
    case OBJECT_CYCLER_STATE_PERCH:
        if (IsObjectCyclerUnsupported(self) || IsActiveColliderNearObjectCycler(self)) {
            SetObjectCyclerState(self, OBJECT_CYCLER_STATE_FLY);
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
    if (self->mode == OBJECT_CYCLER_MODE_PERCH) {
        s32 current = self->state;
        if (current == OBJECT_CYCLER_STATE_FLY || current == OBJECT_CYCLER_STATE_LAND) {
            SendObjectCyclerMessage(self);
        }
    }
}

// The curve's quadratic of the fraction of the state gone by, limited to the unit range: the
// scale DrawObjectCycler shrinks or grows the drawn object by.
static inline f32 EvaluateObjectCyclerStateCurve(ObjectCycler* self, const f32* curve)
{
    f32 base = self->stateStart;
    f32 num = g_gameTime - base;
    f32 den = self->stateEnd - base;
    f32 fraction = num / den;
    f32 scale = curve[0] + fraction * (curve[1] + fraction * curve[2]);
    f32 lo = g_unitRange.lo;
    f32 hi = g_unitRange.hi;
    if (scale < lo) scale = lo;
    else if (hi < scale) scale = hi;
    return scale;
}

// Slot 37: draws the cycler as one of its objects, with its own placed transform. Struck it draws
// obj5D0 shrinking along g_cyclerShrinkCurve, appearing the shown object growing along
// g_cyclerGrowCurve, perched the shown perched object; otherwise the shown object, or, in perch
// mode in the last swapTail of the state, the swap kind's object.
void DrawObjectCycler(ObjectCycler* self, void* camera, void* quads)
{
    CyclerDrawParams params;
    BuildPlacedObjectTransform(self, (Quad16*)quads, (ScaledTransform*)&params);
    switch (self->state) {
    case OBJECT_CYCLER_STATE_STRUCK: {
        params.scale = params.scale * EvaluateObjectCyclerStateCurve(self, g_cyclerShrinkCurve);
        self->obj5D0->desc02()->applyTransform(self->obj5D0, camera, &params);
        break;
    }
    case OBJECT_CYCLER_STATE_APPEAR: {
        params.scale = params.scale * EvaluateObjectCyclerStateCurve(self, g_cyclerGrowCurve);
        self->objs[self->index]->desc02()->applyTransform(self->objs[self->index], camera, &params);
        break;
    }
    case OBJECT_CYCLER_STATE_PERCH: {
        self->altObjects[self->index]->desc02()->applyTransform(self->altObjects[self->index], camera, &params);
        break;
    }
    default: {
        s32 index = self->index;
        if (self->mode == OBJECT_CYCLER_MODE_PERCH && self->swapKind != -1) {
            f32 fraction = (g_gameTime - self->stateStart) / (self->stateEnd - self->stateStart);
            if (1.0f - self->swapTail < fraction) index = self->swapIndex;
        }
        self->objs[index]->desc02()->applyTransform(self->objs[index], camera, &params);
        break;
    }
    }
}

// Slot 45, when it is hit: unless already struck, it is struck, pushed by the event's impulse when
// the event knocks, and tells its group where and how hard (a point message with the event's
// position and velocity). Always returns 1.
s32 HandleObjectCyclerObjectEvent(ObjectCycler* self, ObjectEvent* event)
{
    if (self->state != OBJECT_CYCLER_STATE_STRUCK) {
        SetObjectCyclerState(self, OBJECT_CYCLER_STATE_STRUCK);
        if ((event->eventFlags & OBJECT_EVENT_FLAG_KNOCK) != 0) {
            ApplyColliderImpulseEvent(self, event->strength, &event->pos, &event->velocity);
        }
        if (self->group != 0) {
            SlotMessage message;
            message.kind = CYCLER_MESSAGE_KIND_POINT;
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
// CYCLER_LANDING_SPEED) on a Hermite arc that ends after the fewest whole 1/60 s ticks that keep
// it within the curve limits; leaving a perch it jumps up. Struck plays its sound and drops its
// coins for 2 s; gone leaves its parent; perched sits upright and still for a random time.
void SetObjectCyclerState(ObjectCycler* self, s32 state)
{
    if (self->state == state) {
        return;
    }
    // Leave the old state.
    switch (self->state) {
    case OBJECT_CYCLER_STATE_FLY:
    case OBJECT_CYCLER_STATE_APPEAR:
    case OBJECT_CYCLER_STATE_LAND:
        self->surfaceKind = 0;
        break;
    case OBJECT_CYCLER_STATE_GONE:
        self->desc->addToParent(self);
        break;
    case OBJECT_CYCLER_STATE_PERCH:
        SetColliderAnchors(self, 0, 0, 0, 0);
        self->index = 0;
        self->nextMessageTime = g_gameClock.time + RandomFloatInRange(self->messageIntervalRange.a, self->messageIntervalRange.b);
        break;
    }
    self->maskedObject->visibilityMask = CYCLER_MASKED_VISIBILITY;
    self->stateEnd = g_gameClock.time;
    // Enter the new one.
    switch (state) {
    case OBJECT_CYCLER_STATE_FLY:
    case OBJECT_CYCLER_STATE_APPEAR:
    case OBJECT_CYCLER_STATE_LAND: {
        self->surfaceKind = CYCLER_SURFACE_KIND_FLYING;
        // The target, and the velocity there: a random point about its home and a random
        // velocity, each any heading with a radius and height from their ranges (written out
        // twice: as an inline helper the frame grows and the registers change)
        if (state != OBJECT_CYCLER_STATE_LAND) {
            f32 angle = RandomFloatInRange(-3.14159274f, 3.14159274f);
            f32 radius = RandomFloatInRange(self->targetRadiusRange.a, self->targetRadiusRange.b);
            ComputePolarOffset((Vec3*)&self->targetPos, angle, radius, RandomFloatInRange(self->targetHeightRange.a, self->targetHeightRange.b));
            Vu0::Q(self->targetPos) = Vu0::Add(Vu0::Q(self->targetPos), Vu0::Q(self->initialPos));
        }
        if (state == OBJECT_CYCLER_STATE_LAND) {
            u128 toTarget = Vu0::Sub(Vu0::Q(self->targetPos), Vu0::Q(self->pos));
            Vu0::Q(self->targetVelocity) = Vu0::MulX(Vu0::DivX(toTarget, Vu0::Length(toTarget)), Vu0::Scalar(CYCLER_LANDING_SPEED));
        } else {
            f32 angle = RandomFloatInRange(-3.14159274f, 3.14159274f);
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
        FindEarliestTimeWithinCurveLimits(3, curves[0], CYCLER_ARC_LIMIT, curves[1], CYCLER_ARC_LIMIT, curves[2], CYCLER_ARC_LIMIT, &duration);
        duration = (f32)((s32)(duration * CYCLER_TICKS_PER_SECOND) + 1) * CYCLER_TICK;
        self->stateEnd += duration;
        // Leaving a perch: jump up, and look for the next landing place later
        if (self->state == OBJECT_CYCLER_STATE_PERCH && state == OBJECT_CYCLER_STATE_FLY) {
            SetPlacedObjectVelocityFromFloats(self, self->targetVelocity.x, self->targetVelocity.y, CYCLER_TAKEOFF_SPEED);
            self->nextCheckTime = g_gameClock.time + RandomFloatInRange(self->checkDelay.a, self->checkDelay.b);
        }
        break;
    }
    case OBJECT_CYCLER_STATE_STRUCK:
        StartSoundEffect(CYCLER_SOUND_STRUCK, 0, 0, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        DropRewardPickups(&g_assistController, &self->worldPos, self->coinDropCount, self->coinDropKeepsCountdowns);
        self->stateEnd += CYCLER_STRUCK_TIME;
        break;
    case OBJECT_CYCLER_STATE_GONE:
        self->desc->removeFromParent(self);
        self->state = state;
        self->stateStart = g_gameClock.time;
        return;
    case OBJECT_CYCLER_STATE_PERCH: {
        Mat3 upright;
        RotateMatrixUpright(&self->worldRot, 0, &upright);
        self->desc02()->setRotation(self, &upright);
        self->desc02()->setVelocity(self, (Vec4*)&g_zeroVector);
        self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
        SetColliderAnchors(self, 3, 0, 3, 0);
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

extern const f32 D_0024A218[2] = {3.4028235e+38f, 0.0f};

// In perch mode while flying: when it has a receiver and the next message is due, tells it a
// point (messageSource's world position, or its own) and a direction (its velocity reversed and
// made horizontal), then schedules the next message a random interval (messageIntervalRange)
// later.
void SendObjectCyclerMessage(ObjectCycler* self)
{
    SlotMessage message;
    if (self->messageReceiver && self->nextMessageTime <= g_gameClock.time) {
        message.kind = CYCLER_MESSAGE_KIND_POINT;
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

struct ListedFrameItem {
    u8 pad00[0x18];
    void* frame;            // 0x18
    u8 pad1C[0x34 - 0x1C];
    BaseObject* item;       // 0x34
    ListedFrameItem* next;  // 0x38
};

// Finds a landing place: the nearest point on the world's listed perch objects (each asked
// through its class's slot 10, in its own frame), then the ground within 500 below it; gives 1
// and the point, or 0. nearest is read at its own address (*(u128*)&nearest): through Vu0::Q the
// address stays in a pseudo that CSE keeps in a saved register across the walk, where retail
// forms it again. Left with an integer: the collider list is an s32 that GatherCollidersInSphere
// fills.
s32 FindObjectCyclerGroundPoint(ObjectCycler* self, s128* groundPoint)
{
    ListFrame frame;
    Vec4 hit;
    f32 best = D_0024A218[0];
    for (ListedFrameItem* entry = (ListedFrameItem*)self->world->listedKeepObjects.head; entry != 0; entry = entry->next) {
        Vec4 from;
        Vec4 nearest;
        TransformPointBetweenFrames(0, (PlacedObject*)entry->frame, &self->worldPos, &from);
        ItemPointFn nearestPoint = (ItemPointFn)((void**)entry->item->desc)[10];
        if (nearestPoint != 0) {
            nearestPoint(entry->item, &from, 0, &nearest, 0, 0, 0);
        }
        f32 distance = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(from), *(u128*)&nearest)));
        if (distance < best) {
            best = distance;
            TransformPointBetweenFrames((PlacedObject*)entry->frame, 0, &nearest, &hit);
        }
    }
    if (best < D_0024A218[0]) {
        ColliderSpan span;
        Vec4 below;
        s32 count;
        Collider** list;
        PushBackMemoryMark();
        GatherCollidersInSphere(self->world, self, CYCLER_LANDING_DROP, &hit, 0, 0, &count, &list);
        below = hit;
        below.z = below.z - CYCLER_LANDING_DROP;
        Collider* ground = FindNearestSpanObject(0, &hit, &below, count, list, &span);
        PopBackMemoryMark();
        if (ground != 0) {
            *groundPoint = *(s128*)&span;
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
s32 ChooseObjectCyclerNextState(ObjectCycler* self)
{
    // Written out here and in UpdateObjectCycler: a helper that returns from inside the walk
    // compiles to other code in both
    s32 touching = 0;
    for (ContactRow* row = self->contacts->head; row != 0; row = row->next) {
        if (row->head != 0) {
            touching = 1;
            break;
        }
    }
    s32 next;
    if (Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->targetPos)))) < self->searchRadius) {
        next = OBJECT_CYCLER_STATE_PERCH;
    } else if (touching) {
        next = OBJECT_CYCLER_STATE_FLY;
        self->nextCheckTime = g_gameTime + RandomFloatInRange(self->checkDelay.a, self->checkDelay.b);
    } else {
        SetObjectCyclerState(self, OBJECT_CYCLER_STATE_NONE);
        next = OBJECT_CYCLER_STATE_LAND;
    }
    return next;
}

// The squared length of vec. ToFloatMoved: the qmfc2 is the compiler's and the mtc1 the helper's
// (one cycle each, where the compiler's mtc1 costs two), so in sched2 the difference's load has
// triggerDistance's priority, not one more, and its load and square come before it, as in retail.
static inline f32 LengthSquared(u128 vec)
{
    return Vu0::ToFloatMoved(Vu0::Dot(vec, vec));
}

// Whether the active collider (the player) will soon be near: its point half a second ahead (its
// position plus half its velocity) is within triggerDistance of the cycler. The position is named
// first: its load is expanded before the weight's slot store and passes it in both schedules,
// while the velocity, read inside the sum after the Scalar, waits for the store, as retail's lqc2
// order shows.
s32 IsActiveColliderNearObjectCycler(ObjectCycler* self)
{
    Vec4 point;
    PlacedObject* active = (PlacedObject*)GetActiveSwitchedCollider();
    if (active != 0) {
        Vu0::Vec pos = Vu0::Vec::Of(active->worldPos);
        Vu0::Q(point) = Vu0::MulAddX(pos.q, Vu0::Q(active->velocity), Vu0::Scalar(CYCLER_APPROACH_LOOKAHEAD));
        s32 inside = LengthSquared(Vu0::Sub(Vu0::Q(point), Vu0::Q(self->worldPos))) < self->triggerDistance * self->triggerDistance;
        if (inside) {
            return 1;
        }
    }
    return 0;
}

// Filter for GatherCollidersInSphere: rejects a collider marked not ground or with the same root
// as the cycler's, and otherwise accepts it when the low bit of its high flags is clear.
s32 IsCyclerGroundCandidate(GroundFilterContext* context, GroundCandidate* candidate)
{
    if ((candidate->flags & CYCLER_NOT_GROUND_FLAG) || candidate->root == context->root) return 0;
    u64 high = candidate->flagsHigh;
    return ((s32)high ^ 1) & 1;
}

// True when nothing solid lies below the perched cycler: it gathers colliders within searchRadius
// and tests a segment from the position down by that radius. The test runs at most every 0.05 s;
// between runs it gives 0 (supported).
s32 IsObjectCyclerUnsupported(ObjectCycler* self)
{
    GameClock* clock = &g_gameClock;
    if (clock->time - self->lastLookTime < CYCLER_SUPPORT_LOOK_INTERVAL) {
        return 0;
    }
    PushBackMemoryMark();
    GroundProbe probe;
    GatherCollidersInSphere(self->world, 0, self->searchRadius, &self->worldPos, (s32 (*)(void*, Collider*))(s32 (*)(GroundFilterContext*, GroundCandidate*))IsCyclerGroundCandidate, self, &probe.count, &probe.list);
    probe.below = self->worldPos;
    probe.below.z = probe.below.z - self->searchRadius;
    Collider* ground = FindNearestSpanObject(0, &self->worldPos, &probe.below, probe.count, probe.list, 0);
    PopBackMemoryMark();
    self->lastLookTime = clock->time;
    return ground == 0;
}

// The file's .data, 0x262180 to 0x262250, in retail's order.
PackedFloatPair g_cyclerTargetRadiusRange = { 0x4348000043480000ULL };
PackedFloatPair g_cyclerTargetHeightRange = { 0x42C8000042C80000ULL };
PackedFloatPair g_cyclerTangentRadiusRange = { 0x4448000043FA0000ULL };
PackedFloatPair g_cyclerTangentHeightRange = { 0x43960000C3960000ULL };
PackedFloatPair g_cyclerCheckDelayRange = { 0x4270000041700000ULL };
PackedFloatPair g_cyclerHoldExtraRange = { 0x42F0000041F00000ULL };
PackedFloatPair g_cyclerAdvanceDelayRange = { 0x3E4CCCCD3D4CCCCDULL };
PackedFloatPair g_cyclerWrapDelayRange = { 0x3F4CCCCD3DCCCCCDULL };
PackedFloatPair g_cyclerMessageIntervalRange = { 0x4170000040A00000ULL };
ObjectLink g_objectCyclerLoadLinks[2] = { { 0, 0x256, 0x5D0 }, { 2, 0x259, 0x678 } };
ObjectLink g_objectCyclerStartLinks[2] = { { 4, 0x258, 0x5D8 }, { 2, 0x25A, 0x67C } };
f32 g_cyclerRotationRamp[6] = { 7.0f, 1.0f, 0.25f, 0.0f, 0.0f, 0.0f };
f32 g_cyclerFallPositionSteer[4] = { 0.0f, 0.25f, 0.000250000012f, 0.0f };
f32 g_cyclerFallRotationSteer[4] = { 0.0f, 0.25f, 0.0250000004f, 0.0f };
f32 g_cyclerShrinkCurve[4] = { 1.0f, 1.5f, -2.5f, 0.0f };
f32 g_cyclerGrowCurve[4] = { 0.0f, 2.0f, 0.0f, 0.0f };
