// SPDX-License-Identifier: CC0-1.0
// From 0x19B038 to 0x19C440: the rat (class 0x41, rat.h), which idles and wanders, flees to a rat
// hole when the active collider comes near, hides and comes out again, and drops coins when
// caught; and the rat holes (class 0x7C), which keep themselves in the world's list the rats
// choose from. Its .rodata (0x24C8D0 to 0x24C924) is the jump tables of UpdateRat and
// SetRatState; its .data (0x26AB90 to 0x26ABD0) is the globals below.
// Choice: both its ends are by role (2026-12-13). Its start could be any function start from
// 0x19AF38 to 0x19B0A0 (rail.cpp says why); its end any from 0x19C3D0 (after SetRatState, the
// last reader of its .rodata) to 0x19C728 (StartAimBlendGrid, the first reader of the aim blend
// grid's .data, which starts on 8 right after its own): the functions between read neither
// file's data. Both cuts are where the rat's methods begin and the rat holes' end.
// Its name is ours, after the class [inference: the game's rats, from its behavior alone].
#include "common.h"
#include "assist_controller.h"
#include "game_clock.h"
#include "switched_collider.h"
#include "rat.h"
#include "effect_spawner.h"
#include "globals.h"
#include "object_message.h"
#include "object_event.h"
#include "object_link.h"
#include "list_walk.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/effect_spawner.h"
#include "functions/signal_repeater.h"
#include "functions/matrix.h"
#include "functions/rat.h"
#include "functions/placed_object.h"
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/switched_collider.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/sound_system.h"
#include "math_constants.h"

// The file's .data. g_ratTurnRamp and g_ratApproachCurve are read by StepRat and UpdateRat.
ObjectLink g_ratLoadLinks[1] = { { 0x0, 0x268, 0x5EC } };
ObjectLink g_ratStartLinks[1] = { { 0x4, 0x267, 0x5FC } };
f32 g_ratTurnRamp[4] = { 12.0f, 0.0f, 0.12f, 0.0f };
f32 g_ratApproachCurve[4] = { 500.0f, 1.0f, 0.0f, 0.0f };

// The rat's idle sound (UpdateRat) and the sound of its catch (SetRatState).
#define RAT_SOUND_IDLE 0x3B
#define RAT_SOUND_CAUGHT 0x3A
// The ids of the frames it draws itself with (LoadRat): the wandering cycle below
// RAT_FLEE_FRAME_FIRST_ID, the fleeing cycle from it to RAT_FRAME_LAST_ID.
#define RAT_FRAME_FIRST_ID 0x269
#define RAT_FLEE_FRAME_FIRST_ID 0x279
#define RAT_FRAME_LAST_ID 0x287

// The next idle sound: about three seconds from now (RandomGaussian around clock + 3, spread 1,
// limited to 2.5 either side).
static inline f32 NextRatSoundTime()
{
    return RandomGaussian(g_gameClock.time + 3.0f, 1.0f, 2.5f);
}

// Initializes the collider with idle times 0.5 to 1.0 s, the first idle sound about three seconds
// ahead, and the assist controller's choice of coins to drop.
void InitRat(Rat* self)
{
    InitCollider(self);
    self->idleTimeMax = 1.0f;
    self->idleTimeMin = 0.5f;
    self->nextSoundTime = NextRatSoundTime();
    self->coinDropCount = COIN_DROP_ASSISTED;
}

// Loads the collider, joins its member group, resolves its links, and gathers its frames (ids
// RAT_FRAME_FIRST_ID to RAT_FRAME_LAST_ID), started, into the wandering and the fleeing
// cycle.
void LoadRat(Rat* self, BufferedStream* stream)
{
    s32 id = RAT_FRAME_FIRST_ID;
    LoadCollider(self, stream);
    FindOrBuildMemberGroup((void**)&self->group, self);
    ResolveObjectLinks(self, 1, g_ratLoadLinks);
    for (; id <= RAT_FRAME_LAST_ID; id++) {
        void* frameObject = FindDescendantById(self->world, id, self);
        if (frameObject != NULL) {
            StartAndDetachObject((BaseObject*)frameObject);
            if (id < RAT_FLEE_FRAME_FIRST_ID) {
                self->wanderFrames[self->wanderFrameCount++] = (PlacedObject*)frameObject;
            } else {
                self->fleeFrames[self->fleeFrameCount++] = (PlacedObject*)frameObject;
            }
        }
    }
}

// Resolves its links and starts the placed object, then starts wandering, its frames counted from here.
void StartRat(Rat* self)
{
    ResolveObjectLinks(self, 1, g_ratStartLinks);
    StartPlacedObject(self);
    self->state = RAT_STATE_NONE;
    SetRatState(self, RAT_STATE_WANDER);
    self->frameAdvancePos = self->worldPos;
}

// Registers the collider and appends it to the world's rats.
void AddRat(Rat* self)
{
    RegisterCollider(self);
    AppendToList(&self->world->rats, self);
}

// Unregisters the collider and removes it from the world's rats.
void RemoveRat(Rat* self)
{
    UnregisterCollider(self);
    RemoveFromList(&self->world->rats, self);
}

// Copies the collider but keeps this rat's own link in the world's list of rats.
void CopyRat(Rat* self, Rat* src)
{
    PackedS64 link = self->ratLink;
    CopyCollider(self, src);
    self->ratLink = link;
}

// Where the rat's hole is in the world now.
static inline void GetRatHolePoint(Rat* self, Vec4* out)
{
    RatHole* place = self->hole;
    TransformPointBetweenFrames((PlacedObject*)place->parent, NULL, &place->pos, out);
}

// Physics step of the rat: after the collider step it turns, in the horizontal plane, toward
// its wander point (wandering) or its rat hole (fleeing), and otherwise steers its rotation
// toward zero.
void StepRat(Rat* self, f32 dt)
{
    Vec4 toGoal;
    Mat3 basis;
    Vec4 goal;
    StepCollider(self, dt);
    switch (self->state) {
    case RAT_STATE_WANDER:
        Vu0::Q(toGoal) = Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos));
        toGoal.z = 0.0f;
        BuildBasisFromX(&toGoal, &basis);
        TurnColliderTowardRotation(self, dt, &basis, g_ratTurnRamp);
        break;
    case RAT_STATE_FLEE:
        GetRatHolePoint(self, &goal);
        Vu0::Q(toGoal) = Vu0::Sub(Vu0::Q(goal), Vu0::Q(self->worldPos));
        toGoal.z = 0.0f;
        BuildBasisFromX(&toGoal, &basis);
        TurnColliderTowardRotation(self, dt, &basis, g_ratTurnRamp);
        break;
    default:
        SteerColliderTowardRotation(self, NULL, NULL, &g_zeroVector, self->rotationSpring->gains, dt);
        break;
    }
}

// How near the active collider (half a second ahead) scares an idle or wandering rat, and
// how far it must be before a hidden one comes out.
#define RAT_SCARE_RADIUS 300.0f
#define RAT_SAFE_RADIUS 600.0f

// The squared distance between two points.
static inline f32 RatDistanceSquared(Vec4& a, Vec4& b)
{
    return Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(a), Vu0::Q(b)), Vu0::Sub(Vu0::Q(a), Vu0::Q(b))));
}

// The rat's update method, each frame: its idle sound, its state's transitions (it and its
// neighbors flee to a rat hole once the active collider comes within RAT_SCARE_RADIUS),
// and its speed.
void UpdateRat(Rat* self, f32 dt)
{
    Vec4 dir;
    Vec4 threatPos;
    SwitchedCollider* threat = (SwitchedCollider*)GetActiveSwitchedCollider();
    UpdateCollider(self, dt);
    s32 state = self->state;
    // Where the active collider will be in half a second.
    if (threat != NULL) {
        u128 pos = Vu0::Q(threat->worldPos);
        Vu0::Q(threatPos) = Vu0::MulAddX(pos, Vu0::Q(threat->velocity), Vu0::Scalar(0.5f));
    }
    // The idle sound, every three seconds or so while not caught or hidden.
    if (state < RAT_STATE_CAUGHT) {
        if (state >= RAT_STATE_IDLE && self->nextSoundTime < g_gameClock.time) {
            StartSoundEffect(RAT_SOUND_IDLE, NULL, self, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
            self->nextSoundTime = NextRatSoundTime();
        }
    }
    // The collider comes near an idle or wandering rat: it and those near it flee.
    if (threat != NULL && (u32)state <= RAT_STATE_WANDER && RatDistanceSquared(threatPos, self->worldPos) < RAT_SCARE_RADIUS * RAT_SCARE_RADIUS) {
        ListFrame frame;
        BeginListWalk::Of(&frame, &self->world->rats);
        Rat* other;
        while ((other = NextInList<Rat>::Of(&frame)) != NULL) {
            if (self != other) {
                s32 near = RatDistanceSquared(other->worldPos, self->worldPos) < self->neighborRadius * self->neighborRadius;
                if (near) {
                    SetRatState(other, RAT_STATE_FLEE);
                }
            }
        }
        state = RAT_STATE_FLEE;
        g_activeListFrames = frame.prev;
    } else {
        s32 side;
        s32 stuck;
        switch (state) {
        // Idle: wander once the time is up.
        case RAT_STATE_IDLE:
            if (self->stateEndTime < g_gameClock.time) {
                state = RAT_STATE_WANDER;
            }
            break;
        // Wandering: hop forward when stuck on the ground; rest when the time is up or the point is
        // reached (within 20 horizontally).
        case RAT_STATE_WANDER: {
            stuck = 0;
            if (self->frame == 0 && self->stateStartTime + 0.5f < g_gameClock.time && Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity))) < self->wanderSpeed * 0.1f) {
                stuck = FindColliderFloorContact(self, 0, &side) != NULL;
            }
            if (stuck) {
                Vec4 hop;
                Vu0::Q(hop) = Vu0::MulXSum(Vu0::Q(self->worldRot.r[0]), Vu0::Scalar(self->wanderSpeed * 0.7f), Vu0::Q(g_unitZVector), Vu0::ScalarAt(self->upwardPush));
                self->desc02()->setVelocity(self, &hop);
                break;
            }
            if (self->stateEndTime < g_gameClock.time) {
                state = RAT_STATE_IDLE;
                break;
            }
            if (Vu0::ToFloatMoved(Vu0::DotXY(Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos)), Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos)))) < 20.0f * 20.0f) {
                state = RAT_STATE_IDLE;
            }
            break;
        }
        // Fleeing: hop when stuck; wander again when the time is up; hide once inside the place.
        case RAT_STATE_FLEE: {
            stuck = 0;
            if (self->frame == 0 && self->stateStartTime + 0.7f < g_gameClock.time && Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity))) < self->fleeSpeed * 0.3f) {
                stuck = FindColliderFloorContact(self, 0, &side) != NULL;
            }
            if (stuck) {
                Vec4 hop;
                Vu0::Q(hop) = Vu0::MulXSum(Vu0::Q(self->worldRot.r[0]), Vu0::Scalar(self->fleeSpeed * 0.5f), Vu0::Q(g_unitZVector), Vu0::ScalarAt(self->upwardPush));
                self->desc02()->setVelocity(self, &hop);
                break;
            }
            if (self->stateEndTime < g_gameClock.time) {
                state = RAT_STATE_WANDER;
                break;
            }
            if (self->hole != NULL && TestPointAgainstObjectShape((PlacedObject*)self->hole, &self->worldPos) != 0) {
                state = RAT_STATE_HIDDEN;
            }
            break;
        }
        case RAT_STATE_CAUGHT:
            break;
        // Hidden: come out and wander after the time once the collider is farther than
        // RAT_SAFE_RADIUS (the walk over the rats tests this rat's own distance,
        // under the scare radius, which then always fails); else stay still.
        case RAT_STATE_HIDDEN:
            if (self->stateEndTime < g_gameClock.time && threat != NULL && RAT_SAFE_RADIUS * RAT_SAFE_RADIUS < RatDistanceSquared(self->worldPos, threat->worldPos)) {
                ListFrame frame;
                s32 anyScared = 0;
                BeginListWalk::Of(&frame, &self->world->rats);
                while (NextInList<Rat>::Of(&frame) != NULL) {
                    if (RatDistanceSquared(self->worldPos, threat->worldPos) < RAT_SCARE_RADIUS * RAT_SCARE_RADIUS) {
                        anyScared = 1;
                        break;
                    }
                }
                if (anyScared != 0) {
                    self->stateEndTime = g_gameClock.time + RandomFloatInRange(0.2f, 3.0f);
                } else {
                    state = RAT_STATE_WANDER;
                }
                g_activeListFrames = frame.prev;
            } else {
                self->desc02()->setVelocity(self, &g_zeroVector);
                self->desc02()->setSpin(self, &g_zeroVector);
            }
            break;
        }
    }
    SetRatState(self, state);
    // Wandering and fleeing run toward their point, slower near the rat hole (within 500, the
    // quadratic g_ratApproachCurve) and while still turned away from it.
    switch (state) {
    case RAT_STATE_WANDER:
    case RAT_STATE_FLEE: {
        f32 speed;
        if (state == RAT_STATE_WANDER) {
            Vu0::Q(self->heading) = Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos));
            speed = self->wanderSpeed;
        } else {
            speed = self->fleeSpeed;
            Vec4 holePoint;
            GetRatHolePoint(self, &holePoint);
            u128 toPlace = Vu0::Sub(Vu0::Q(holePoint), Vu0::Q(self->worldPos));
            f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(toPlace, toPlace)));
            if (dist < 500.0f) {
                speed = self->fleeSpeed <? (g_ratApproachCurve[0] + dist * (g_ratApproachCurve[1] + dist * g_ratApproachCurve[2]));
            }
            Vu0::Q(self->heading) = toPlace;
        }
        // Full speed facing the heading, none facing away or sideways.
        dir = self->heading;
        Vu0::Q(dir) = Vu0::DivX(Vu0::Q(dir), Vu0::Length(Vu0::Q(dir)));
        f32 facing = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(self->worldRot.r[0]), Vu0::Q(dir)));
        f32 lo = 0.0f;
        f32 hi = 1.0f;
        if (facing < lo) {
            facing = lo;
        } else if (hi < facing) {
            facing = hi;
        }
        self->currentSpeed = facing * speed;
        ResetRootRestFrames(self);
        return;
    }
    case RAT_STATE_IDLE:
    case RAT_STATE_CAUGHT:
    case RAT_STATE_HIDDEN:
        self->currentSpeed = 0.0f;
        return;
    }
}

// The contact value method: a contact whose normal points mostly up (z over 0.7) gets friction 3
// while the rat wanders, 5 otherwise, and bounce 0.1.
void ComputeRatContactValues(Rat* self, BodyContact* contact)
{
    if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(g_unitZVector), Vu0::Q(contact->normal))) > 0.7f) {
        if (self->state == RAT_STATE_WANDER) {
            contact->friction = 3.0f;
        } else {
            contact->friction = 5.0f;
        }
        contact->bounce = 0.1f;
    }
}

extern f32 g_contactSideSigns[];

// The contact resolver: on a contact that is floor under this end (its signed normal's z at least
// 0.7), while the rat moves, adds to the end's velocity its heading times minus its speed, kept
// level (the part along its up axis removed).
void ResolveRatContact(Rat* self, BodyContact* contact, s32 index)
{
    ContactEnd* end = &contact->end[index];
    if (contact->normal.z * g_contactSideSigns[index] < 0.7f) {
        return;
    }
    if (0.0001f < self->currentSpeed) {
        Vec4 push;
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(self->worldRot.r[0]), Vu0::Scalar(-self->currentSpeed));
        Vu0::Q(push) = Vu0::Sub(Vu0::Q(push), Vu0::MulX(Vu0::Q(self->worldRot.r[2]), Vu0::Dot(Vu0::Q(push), Vu0::Q(self->worldRot.r[2]))));
        Vu0::Q(end->velocity) = Vu0::Add(Vu0::Q(push), Vu0::Q(end->velocity));
    }
}

// Object flag bit 32: the object is not drawn [inference: the draw slots that test it return].
#define OBJECT_FLAG_HIDE_DRAW 0x100000000ULL

// The rat's transform method (the placement transform): hands its transform to the object that
// shows its state: its idle object while idle, the wandering cycle's current frame while wandering
// and the fleeing cycle's while fleeing (the frame advancing each time the rat has moved
// farther than the state's frame step since the last change: a flipbook run cycle); nothing while
// hidden or when flag bit 32 is set.
void ApplyRatTransform(Rat* self, void* cam, void* xf)
{
    Vec4 transform[4];
    ListFrame frame;
    PlacedObject* obj;
    if (self->state == RAT_STATE_HIDDEN) {
        return;
    }
    if (self->flags & OBJECT_FLAG_HIDE_DRAW) {
        return;
    }
    BuildPlacedObjectTransform(self, (Quad16*)xf, (ScaledTransform*)transform);
    switch (self->state) {
    case RAT_STATE_IDLE:
        obj = self->idleObject;
        obj->desc02()->applyTransform(obj, cam, transform);
        break;
    case RAT_STATE_WANDER: {
        f32 stepSquared = self->wanderFrameStep * self->wanderFrameStep;
        u128 moved = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->frameAdvancePos));
        s32 far = stepSquared < Vu0::ToFloatMoved(Vu0::Dot(moved, moved));
        if (far) {
            self->frame = (self->frame + 1) % self->wanderFrameCount;
            Vu0::Q(self->frameAdvancePos) = Vu0::Q(self->worldPos);
        }
        obj = self->wanderFrames[self->frame];
        obj->desc02()->applyTransform(obj, cam, transform);
        break;
    }
    case RAT_STATE_FLEE: {
        f32 stepSquared = self->fleeFrameStep * self->fleeFrameStep;
        u128 moved = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->frameAdvancePos));
        s32 far = stepSquared < Vu0::ToFloatMoved(Vu0::Dot(moved, moved));
        if (far) {
            self->frame = (self->frame + 1) % self->fleeFrameCount;
            Vu0::Q(self->frameAdvancePos) = Vu0::Q(self->worldPos);
        }
        obj = self->fleeFrames[self->frame];
        obj->desc02()->applyTransform(obj, cam, transform);
        break;
    }
    default:
        return;
    }
}

// Object event slot of the rat (it is hit): the first time, it is caught and sends kind 6,
// with the event's position and velocity, to its group's object; always returns 1 (handled).
s32 HandleRatObjectEvent(Rat* self, ObjectEvent* event)
{
    SlotMessage message;
    if (self->state != RAT_STATE_CAUGHT) {
        SetRatState(self, RAT_STATE_CAUGHT);
        BaseObject* groupObject = self->group;
        if (groupObject != NULL) {
            message.flags = SPAWN_MESSAGE_DIRECTION | SPAWN_MESSAGE_POINT;
            message.vb = event->pos;
            message.va = event->velocity;
            groupObject->desc->receiveMessage(groupObject, &message);
        }
    }
    return 1;
}

// Picks the rat hole to flee to: of the world's rat holes within neighborRadius, the one
// whose segment from the rat passes farthest from the active collider (among those whose
// segment is nearest the collider at the rat's own end, the nearest place), kept in hole.
void ChooseRatHole(Rat* self)
{
    ListFrame frame;
    Vec4 point;
    f32 along;
    f32 dist;
    f32 bestDist;
    f32 bestAlong;
    f32 bestLen;
    RatHole* best;
    if (GetActiveSwitchedCollider() == NULL) {
        return;
    }
    best = NULL;
    bestDist = 0.0f;
    BeginListWalk::Of(&frame, &self->world->ratHoles);
    RatHole* place;
    while ((place = NextInList<RatHole>::Of(&frame)) != NULL) {
        TransformPointBetweenFrames((PlacedObject*)place->parent, NULL, &place->pos, &point);
        f32 reach = self->neighborRadius;
        f32 reachSquared = reach * reach;
        u128 offset = Vu0::Sub(Vu0::Q(point), Vu0::Q(self->worldPos));
        s32 far = reachSquared < Vu0::ToFloatMoved(Vu0::Dot(offset, offset));
        if (!far) {
            // How far the collider is from the segment rat -> place, and where along it.
            MeasurePointToSegment(&((PlacedObject*)GetActiveSwitchedCollider())->worldPos, &self->worldPos, &point, &along, &dist);
            f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(point), Vu0::Q(self->worldPos))));
            if (bestDist < dist || (along < 0.0001f && bestAlong < 0.0001f && len < bestLen)) {
                bestAlong = along;
                bestDist = dist;
                best = place;
                bestLen = len;
            }
        }
    }
    self->hole = best;
    g_activeListFrames = frame.prev;
}

// Hides the rat in its rat hole (suspend non-zero: it leaves the world's rats and its
// companion object is turned off) or brings it out (it rejoins the list, its companion is turned on
// and it is placed clear of contacts at the rat hole). Its collider and all its parts are
// listed or unlisted accordingly, and its velocities zeroed.
void SetRatHidden(Rat* self, s32 suspend)
{
    if (suspend != 0) {
        RemoveFromList(&self->world->rats, self);
        self->companionObject->desc->removeFromParent(self->companionObject);
    } else {
        Quad4 holePoint;
        AppendToList(&self->world->rats, self);
        self->companionObject->desc->addToParent(self->companionObject);
        GetRatHolePoint(self, (Vec4*)&holePoint);
        PlaceColliderClearOfContacts((Collider*)self, (Vec4*)&holePoint, (Vec4*)&g_unitZVector);
    }
    SetColliderPartListed(self, suspend == 0);
    ListWalk parts(&self->parts);
    void* part = parts.Next();
    while (part != NULL) {
        SetColliderPartListed((Rat*)part, suspend == 0);
        part = parts.Next();
    }
    self->desc02()->setVelocity(self, &g_zeroVector);
    self->desc02()->setSpin(self, &g_zeroVector);
}

// Switches the rat to a new state (nothing if unchanged): leaving the rat hole brings it
// out; idle lasts a random time between idleTimeMin and idleTimeMax, wandering heads for a random
// point within wanderRadius for 3 to 5 s, fleeing heads for a chosen rat hole for up to 10 s,
// caught plays its sound and drops its coins (DropRewardPickups) before it leaves the world, and
// hidden suspends it for 3 to 15 s.
void SetRatState(Rat* self, s32 state)
{
    Vec4 offset;
    if (self->state == state) {
        return;
    }
    if (self->state == RAT_STATE_HIDDEN) {
        SetRatHidden(self, 0);
        self->hole = NULL;
    }
    self->companionObject->visibilityMask = 14;
    self->stateEndTime = g_gameClock.time;
    switch (state) {
    case RAT_STATE_IDLE:
        self->stateEndTime = self->stateEndTime + RandomFloatInRange(self->idleTimeMin, self->idleTimeMax);
        self->frame = 0;
        Vu0::Q(self->frameAdvancePos) = Vu0::Q(self->worldPos);
        break;
    case RAT_STATE_WANDER: {
        f32 angle = RandomFloatInRange(0.0f, TWO_PI);
        f32 radius = RandomFloatInRange(0.0f, self->wanderRadius);
        ComputePolarOffset((Vec3*)&offset, angle, radius, 0.0f);
        Vu0::Q(self->wanderPoint) = Vu0::Add(Vu0::Q(self->initialPos), Vu0::Q(offset));
        self->frame = 0;
        self->stateEndTime = self->stateEndTime + RandomFloatInRange(3.0f, 5.0f);
        break;
    }
    case RAT_STATE_FLEE:
        ChooseRatHole(self);
        self->stateEndTime = self->stateEndTime + 10.0f;
        self->frame = 0;
        break;
    case RAT_STATE_CAUGHT:
        StartSoundEffect(RAT_SOUND_CAUGHT, NULL, NULL, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        DropRewardPickups(&g_assistController, &self->worldPos, self->coinDropCount, self->coinDropKeepsCountdowns);
        self->desc->removeFromParent(self);
        break;
    case RAT_STATE_HIDDEN:
        SetRatHidden(self, 1);
        self->stateEndTime = self->stateEndTime + RandomFloatInRange(3.0f, 15.0f);
        break;
    }
    self->state = state;
    self->stateStartTime = g_gameClock.time;
}

// Registers the rat hole and appends it to the world's rat holes.
void RegisterRatHole(BaseObject* self)
{
    RegisterObject(self);
    AppendToList(&self->world->ratHoles, self);
}

// Unregisters the rat hole and removes it from the world's rat holes.
void UnregisterRatHole(BaseObject* self)
{
    UnregisterObject(self);
    RemoveFromList(&self->world->ratHoles, self);
}
