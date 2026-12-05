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

// Initialises the collider part, sets the state to -1, points the cycler's random ranges (target
// and tangent radii and heights, check delay, hold, advance, wrap and message intervals) at their
// default tables, sets swapKind to -1, indexStep to 1, and adds itself to the world's list at
// +0x1C48.
void InitObjectCycler(ObjectCycler* self)
{
    InitCollider(self);
    self->state = -1;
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
    self->coinDropCount = -1;
    AppendToList(&self->world->objectCyclers, self);
}

// Loads the collider, resolves its links and group, then finds the objects with ids 0x23C to 0x24B,
// starting each and adding it to the list of cycled objects (remembering the index of the swap kind
// in mode 1). In mode 1 it also gathers the eight alternative objects with ids 0x24D to 0x254 and
// removes itself from the world's list at +0x1C48.
void LoadObjectCycler(ObjectCycler* self, void* stream)
{
    u32 i;
    LoadCollider(self, (BufferedStream*)stream);
    ResolveObjectLinks(self, 2, g_objectCyclerLoadLinks);
    FindOrBuildMemberGroup((void**)&self->group, self);
    for (i = 0; i < 16; i++) {
        s32 kind = i + 0x23C;
        BaseObject* object = FindFirstObjectByIdMode1(self->world, kind, self);
        if (!object)
            continue;
        ResolveAndStartObject(object);
        if (self->mode == 1) {
            if (self->swapKind == kind)
                self->swapIndex = self->count;
        }
        self->objs[self->count++] = (PlacedObject*)object;
    }
    if (self->mode == 1) {
        for (i = 0; i < 8; i++) {
            BaseObject* object = FindFirstObjectByIdMode1(self->world, i + 0x24D, self);
            if (object) {
                ResolveAndStartObject(object);
                self->altObjects[self->altCount++] = (PlacedObject*)object;
            }
        }
    }
    if (self->mode) {
        if (IsInList(&self->world->objectCyclers, self))
            RemoveFromList(&self->world->objectCyclers, self);
    }
}

// The copy method: copies the collider, keeps the cycler's own pair at 0x5DC, and then restarts its
// looping sound (effect 0x41) in mode 0 or, in other modes, takes the object out of the world's
// list at 0x1C48.
void CopyObjectCycler(ObjectCycler* self, ObjectCycler* src)
{
    PackedFloatPair savedPair;
    savedPair = self->f5DC;
    CopyCollider(self, src);
    self->f5DC = savedPair;
    if (self->mode == 0) {
        StartSoundEffect(0x41, (PlayingSound**)&self->handle, self, 0, 700.0f, 10.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    } else {
        if (IsInList(&self->world->objectCyclers, self) != 0) {
            RemoveFromList(&self->world->objectCyclers, self);
        }
    }
}

// In mode 0, stops the cycler's playing sound when flag is set and starts it (effect 0x41)
// otherwise.
void SetObjectCyclerHandle(ObjectCycler* self, s32 flag)
{
    if (self->mode == 0) {
        if (flag != 0) {
            StopSoundRecord((PlayingSound*)self->handle, 0);
        } else {
            StartSoundEffect(0x41, (PlayingSound**)&self->handle, self, 0, 700.0f, 10.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
    }
}

// Resolves the cycler's links; in mode 1 draws its first check and message times from their random
// ranges; enters its start state, starts it as a placed object and sets searchRadius to twice its
// radius.
void StartObjectCycler(ObjectCycler* self)
{
    ResolveObjectLinks(self, 2, g_objectCyclerStartLinks);
    if (self->mode == 1) {
        f32 delay = RandomFloatInRange(self->checkDelay.a, self->checkDelay.b);
        self->nextCheckTime = g_gameClock.time + delay;
        delay = RandomFloatInRange(self->messageIntervalRange.a, self->messageIntervalRange.b);
        self->nextMessageTime = g_gameClock.time + delay;
    }
    SetObjectCyclerState(self, self->startState);
    StartPlacedObject(self);
    self->searchRadius = self->sphereRadius + self->sphereRadius;
}

// The cycler's forces each step: in the flying states (0, 3, 5) it follows a Hermite arc to its
// target, banking into the turn; struck (1) it falls and stops; in state 6 the plain collider
// step. spin, the ramp's output, is read and written at its own address (*(u128*)&spin): through
// Vu0::Q its address stays in a saved register, where retail forms it again for each call.
void StepObjectCycler(ObjectCycler* self, f32 dt)
{
    switch (self->state) {
    case 0:
    case 3:
    case 5: {
        Vec4 pos;
        Vec4 vel;
        Vec4 accel;
        Vec4 spin;
        Mat3 basis;
        f32 segmentTime = self->stateEnd + dt - g_gameClock.time;
        EvaluateHermiteVectorSegment(segmentTime, dt, 1.0f, &self->pos, &self->velocity, &self->targetPos, &self->targetVelocity, &pos, &vel, 0);
        Vu0::Q(accel) = Vu0::Sub(Vu0::Q(vel), Vu0::Q(self->velocity));
        *(u128*)&spin = Vu0::FromFloat(1.0f / dt);
        Vu0::Q(accel) = Vu0::MulX(Vu0::Q(accel), *(u128*)&spin);
        ClampVectorLength(&accel, &accel, 3000.0f);
        AddColliderForce(self, &accel);
        Vu0::Q(accel) = Vu0::Sub(Vu0::Q(accel), Vu0::Q(self->gravity));
        BuildBasisFromXAndZHint(&vel, &accel, &basis);
        ApproachRotationWithRamp(&self->rot, &basis, (RampProfile*)g_cyclerRotationRamp, dt, 0, &spin);
        self->desc02()->setSpin(self, &spin);
        break;
    }
    case 1:
        AddColliderForce(self, &self->gravity);
        SteerColliderTowardPosition(self, 0, 0, (Vec4*)&g_zeroVector, g_cyclerFallPositionSteer, dt);
        SteerColliderTowardRotation(self, 0, 0, (Vec4*)&g_zeroVector, g_cyclerFallRotationSteer, dt);
        break;
    case 6:
        StepCollider(self, dt);
        break;
    }
}

// Per-frame update of the cycler. When the state's end time has passed it moves on (1 to 2, 5 to
// the chosen state, 6 to 0, others restart 0). In the moving states mode 0 loops a sound and cycles
// the index, mode 1 looks for ground to go to and ping-pongs the index; a contact after 0.15 s ends
// the state. State 6 advances the alternative index on random delays.
void UpdateObjectCycler(ObjectCycler* self, f32 dt)
{
    UpdateCollider(self, dt);
    // The state's time is up: move on.
    if (self->stateEnd <= g_gameClock.time) {
        s32 next = self->state;
        switch (next) {
        case 0:
        case 3:
            SetObjectCyclerState(self, -1);
            next = 0;
            break;
        case 1:
            next = 2;
            break;
        case 5:
            next = ChooseObjectCyclerNextState(self);
            break;
        case 6:
            next = 0;
            break;
        default:
            break;
        }
        SetObjectCyclerState(self, next);
    }
    // Flying: mode 0 cycles its frames every frame with its sound; mode 1 looks for a place to
    // land now and then and flaps its frames back and forth. Touching anything ends the flight.
    s32 st = self->state;
    switch (st) {
    case 0:
    case 3:
    case 5: {
        s32 sub = self->mode;
        switch (sub) {
        case 0:
            if (self->handle == 0) {
                StartSoundEffect(0x41, (PlayingSound**)&self->handle, self, 0, 700.0f, 10.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            }
            self->index = (self->index + 1) % self->count;
            break;
        case 1:
            if (st == 0) {
                if (self->nextCheckTime <= g_gameClock.time) {
                    s128 groundPoint;
                    if (FindObjectCyclerGroundPoint(self, &groundPoint)) {
                        *(s128*)&self->targetPos = groundPoint;
                        SetObjectCyclerState(self, 5);
                    } else {
                        self->nextCheckTime = g_gameClock.time + RandomFloatInRange(self->checkDelay.a, self->checkDelay.b);
                    }
                }
            }
            if (self->nextStepTime <= g_gameClock.time) {
                s32 n = self->count;
                if (n >= 2) {
                    s32 stepped = self->index + self->indexStep;
                    self->index = stepped;
                    if (stepped >= n) {
                        self->index = n - 2;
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
        if (0.15f < g_gameClock.time - self->stateStart) {
            ContactRow03* n = self->contacts->head;
            if (n != 0) {
                for (; n != 0; n = n->next) {
                    if (n->head != 0) {
                        self->stateEnd = g_gameClock.time;
                        break;
                    }
                }
            }
        }
        break;
    }
    // Perched: leave when its support goes or the active collider comes near; otherwise step
    // through the perched frames on random delays.
    case 6:
        if (IsObjectCyclerUnsupported(self) || IsActiveColliderNearObjectCycler(self)) {
            SetObjectCyclerState(self, 0);
        } else if (self->nextAdvanceTime <= g_gameClock.time) {
            s32 idx = (self->index + 1) % self->altCount;
            self->index = idx;
            self->nextAdvanceTime = g_gameClock.time;
            f32 delayLo, delayHi;
            if (idx == 0) {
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
    if (self->mode == 1) {
        s32 current = self->state;
        if (current == 0 || current == 5) {
            SendObjectCyclerMessage(self);
        }
    }
}

// Draws the cycler's current object with the placed object's transform. In state 1 the object is
// scaled by a quadratic shrink curve of the fraction of the state elapsed, in state 3 by a growth
// curve (both limited to the unit range), in state 6 an alternative object is drawn, and otherwise
// object index (or, in mode 1 near the end of the state, the swap index) is drawn.
void DrawObjectCycler(ObjectCycler* self, void* camera, void* quads)
{
    CyclerDrawParams params;
    BuildPlacedObjectTransform(self, (Quad16*)quads, (ScaledTransform*)&params);
    switch (self->state) {
    case 1: {
        f32 base = self->stateStart;
        f32 num = g_gameTime - base;
        f32 den = self->stateEnd - base;
        f32 fraction = num / den;
        f32 scale = g_cyclerShrinkCurve[0] + fraction * (g_cyclerShrinkCurve[1] + fraction * g_cyclerShrinkCurve[2]);
        f32 lo = g_unitRange.lo;
        f32 hi = g_unitRange.hi;
        if (scale < lo) scale = lo;
        else if (hi < scale) scale = hi;
        params.scale = params.scale * scale;
        self->obj5D0->desc02()->applyTransform(self->obj5D0, camera, &params);
        break;
    }
    case 3: {
        f32 base = self->stateStart;
        f32 num = g_gameTime - base;
        f32 den = self->stateEnd - base;
        f32 fraction = num / den;
        f32 scale = g_cyclerGrowCurve[0] + fraction * (g_cyclerGrowCurve[1] + fraction * g_cyclerGrowCurve[2]);
        f32 lo = g_unitRange.lo;
        f32 hi = g_unitRange.hi;
        if (scale < lo) scale = lo;
        else if (hi < scale) scale = hi;
        params.scale = params.scale * scale;
        self->objs[self->index]->desc02()->applyTransform(self->objs[self->index], camera, &params);
        break;
    }
    case 6: {
        self->altObjects[self->index]->desc02()->applyTransform(self->altObjects[self->index], camera, &params);
        break;
    }
    default: {
        s32 idx = self->index;
        if (self->mode == 1 && self->swapKind != -1) {
            f32 fraction = (g_gameTime - self->stateStart) / (self->stateEnd - self->stateStart);
            if (1.0f - self->swapTail < fraction) idx = self->swapIndex;
        }
        self->objs[idx]->desc02()->applyTransform(self->objs[idx], camera, &params);
        break;
    }
    }
}

// On an object event, if the cycler is not already in state 1, enters it, applies the event's
// impulse when it knocks (OBJECT_EVENT_FLAG_KNOCK), and forwards a kind-6 message with the event's
// position and velocity to the cycler's group. Always returns 1.
s32 HandleObjectCyclerObjectEvent(ObjectCycler* self, ObjectEvent* ev)
{
    if (self->state != 1) {
        SetObjectCyclerState(self, 1);
        if ((ev->eventFlags & OBJECT_EVENT_FLAG_KNOCK) != 0) {
            ApplyColliderImpulseEvent(self, ev->strength, &ev->pos, &ev->velocity);
        }
        if (self->group != 0) {
            SlotMessage message;
            message.kind = 6;
            message.vb = ev->pos;
            message.va = ev->velocity;
            self->group->desc->receiveMessage(self->group, &message);
        }
    }
    return 1;
}

// Leaves the old state (stopping its flag, calling method 2, or for 6 clearing anchors and
// scheduling the next message) and enters the new one. States 0, 3 and 5 pick a random target and
// tangent and end after a whole number of 1/60 s ticks found from the curve limits; 1 plays sound
// 0x3A and drops its coins (DropRewardPickups); 2 calls method 3; 6 sets up the alternative pose.
void SetObjectCyclerState(ObjectCycler* self, s32 state)
{
    if (self->state == state) {
        return;
    }
    // Leave the old state.
    switch (self->state) {
    case 0:
    case 3:
    case 5:
        self->surfaceKind = 0;
        break;
    case 2:
        self->desc->addToParent(self);
        break;
    case 6:
        SetColliderAnchors(self, 0, 0, 0, 0);
        self->index = 0;
        self->nextMessageTime = g_gameClock.time + RandomFloatInRange(self->messageIntervalRange.a, self->messageIntervalRange.b);
        break;
    }
    self->maskedObject->visibilityMask = 14;
    self->stateEnd = g_gameClock.time;
    // Enter the new one.
    switch (state) {
    // Flying: a random point about its home (or the landing point in 5), reached on a Hermite arc
    // in the shortest whole number of ticks that keeps the curve within its limits.
    case 0:
    case 3:
    case 5: {
        self->surfaceKind = 11;
        if (state != 5) {
            f32 angle = RandomFloatInRange(-3.14159274f, 3.14159274f);
            f32 radius = RandomFloatInRange(self->targetRadiusRange.a, self->targetRadiusRange.b);
            ComputePolarOffset((Vec3*)&self->targetPos, angle, radius, RandomFloatInRange(self->targetHeightRange.a, self->targetHeightRange.b));
            Vu0::Q(self->targetPos) = Vu0::Add(Vu0::Q(self->targetPos), Vu0::Q(self->initialPos));
        }
        if (state == 5) {
            u128 toTarget = Vu0::Sub(Vu0::Q(self->targetPos), Vu0::Q(self->pos));
            Vu0::Q(self->targetVelocity) = Vu0::MulX(Vu0::DivX(toTarget, Vu0::Length(toTarget)), Vu0::Scalar(50.0f));
        } else {
            f32 angle = RandomFloatInRange(-3.14159274f, 3.14159274f);
            f32 radius = RandomFloatInRange(self->tangentRadiusRange.a, self->tangentRadiusRange.b);
            ComputePolarOffset((Vec3*)&self->targetVelocity, angle, radius, RandomFloatInRange(self->tangentHeightRange.a, self->tangentHeightRange.b));
        }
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
        FindEarliestTimeWithinCurveLimits(3, curves[0], 1500.0, curves[1], 1500.0, curves[2], 1500.0, &duration);
        duration = (f32)((s32)(duration * 60.0f) + 1) * 0.0166666675f;
        self->stateEnd += duration;
        if (self->state == 6 && state == 0) {
            SetPlacedObjectVelocityFromFloats(self, self->targetVelocity.x, self->targetVelocity.y, 400.0f);
            self->nextCheckTime = g_gameClock.time + RandomFloatInRange(self->checkDelay.a, self->checkDelay.b);
        }
        break;
    }
    // Struck: a sound and a coin drop, gone after 2 s.
    case 1:
        StartSoundEffect(0x3A, 0, 0, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        DropRewardPickups(&g_assistController, &self->worldPos, self->coinDropCount, self->coinDropKeepsCountdowns);
        self->stateEnd += 2.0f;
        break;
    case 2:
        self->desc->removeFromParent(self);
        self->state = state;
        self->stateStart = g_gameClock.time;
        return;
    // Perched: upright and still, for a random time.
    case 6: {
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

// When the cycler has a receiver and its next-message time has come, sends it a type-6 message
// holding the cycler's world position and its direction (the 0x150 vector negated in x, z zeroed),
// then schedules the next one a random interval (messageIntervalRange) later.
void SendObjectCyclerMessage(ObjectCycler* self)
{
    SlotMessage message;
    if (self->messageReceiver && self->nextMessageTime <= g_gameClock.time) {
        message.kind = 6;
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

// Finds a landing place: the nearest point on the world's listed perch objects, then the ground
// within 500 below it; gives 1 and the point, or 0. nearest is read at its own address
// (*(u128*)&nearest): through Vu0::Q the address stays in a pseudo that CSE keeps in a saved
// register across the walk, where retail forms it again. Left with an integer: the collider list
// is an s32 that GatherCollidersInSphere fills.
s32 FindObjectCyclerGroundPoint(ObjectCycler* self, s128* groundPoint)
{
    ListFrame frame;
    Vec4 hit;
    f32 best = D_0024A218[0];
    for (ListedFrameItem* entry = (ListedFrameItem*)self->world->listedKeepObjects.head; entry != 0; entry = entry->next) {
        Vec4 from;
        Vec4 nearest;
        TransformPointBetweenFrames(0, (PlacedObject*)entry->frame, &self->worldPos, &from);
        ItemPointFn fn = (ItemPointFn)((void**)entry->item->desc)[10];
        if (fn != 0) {
            fn(entry->item, &from, 0, &nearest, 0, 0, 0);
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
        GatherCollidersInSphere(self->world, self, 500.0f, &hit, 0, 0, &count, &list);
        below = hit;
        below.z = below.z - 500.0f;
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

// Picks the cycler's next state: 6 when it is within searchRadius of its anchor point (targetPos), else
// 0 (and a new check time is drawn) when some contact row has a member, else -1 is set and 5 is
// returned.
s32 ChooseObjectCyclerNextState(ObjectCycler* self)
{
    s32 touching = 0;
    s32 next;
    for (ContactRow03* n = self->contacts->head; n != 0; n = n->next) {
        if (n->head != 0) {
            touching = 1;
            break;
        }
    }
    if (Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->targetPos)))) < self->searchRadius) {
        next = 6;
    } else if (touching) {
        next = 0;
        self->nextCheckTime = g_gameTime + RandomFloatInRange(self->checkDelay.a, self->checkDelay.b);
    } else {
        SetObjectCyclerState(self, -1);
        next = 5;
    }
    return next;
}

// The squared length of vec. ToFloatMoved: the qmfc2 is the compiler's and the mtc1 the helper's
// (one cycle each, where the compiler's mtc1 costs two), so in sched2 the difference's load has
// f684's priority, not one more, and f684's load and square come before it, as in retail.
static inline f32 LengthSquared(u128 vec)
{
    return Vu0::ToFloatMoved(Vu0::Dot(vec, vec));
}

// Whether the active collider's point (its position plus half its velocity) is within f684 of
// the cycler. The position is named first: its load is expanded before the weight's slot store
// and passes it in both schedules, while the velocity, read inside the sum after the Scalar,
// waits for the store, as retail's lqc2 order shows.
s32 IsActiveColliderNearObjectCycler(ObjectCycler* self)
{
    Vec4 point;
    PlacedObject* active = (PlacedObject*)GetActiveSwitchedCollider();
    if (active != 0) {
        Vu0::Vec pos = Vu0::Vec::Of(active->worldPos);
        Vu0::Q(point) = Vu0::MulAddX(pos.q, Vu0::Q(active->velocity), Vu0::Scalar(0.5f));
        s32 inside = LengthSquared(Vu0::Sub(Vu0::Q(point), Vu0::Q(self->worldPos))) < self->triggerDistance * self->triggerDistance;
        if (inside) {
            return 1;
        }
    }
    return 0;
}

// Filter for GatherCollidersInSphere: rejects a collider with flag bit 43 set or the same root as
// the cycler's, and otherwise accepts it when the low bit of its high flags is clear.
s32 IsCyclerGroundCandidate(GroundFilterContext* context, GroundCandidate* candidate)
{
    if ((candidate->flags & 0x80000000000ULL) || candidate->root == context->root) return 0;
    u64 high = candidate->flagsHigh;
    return ((s32)high ^ 1) & 1;
}

// True when nothing solid lies below the cycler: it gathers colliders within searchRadius and tests
// a segment from the position down by that radius. The test runs at most every 0.05 s; between runs
// it gives 0 (supported).
s32 IsObjectCyclerUnsupported(ObjectCycler* self)
{
    GameClock* clock = &g_gameClock;
    if (clock->time - self->lastLookTime < 0.05f) {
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
