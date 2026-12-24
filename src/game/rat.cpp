// SPDX-License-Identifier: CC0-1.0
// The rat (rat.h) and the rat holes it hides in (RatHole).
#include "common.h"
#include "object_motion.h"
#include "ramp_profile.h"
#include "assist_controller.h"
#include "attack_kind.h"
#include "game_clock.h"
#include "controllable.h"
#include "rat.h"
#include "effect_spawner.h"
#include "aim_spot.h"
#include "triggered_effect.h"
#include "world.h"
#include "object_event.h"
#include "object_link.h"
#include "list_walk.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/triggered_effect.h"
#include "functions/object_finder.h"
#include "functions/signal_repeater.h"
#include "functions/matrix.h"
#include "functions/rat.h"
#include "functions/placed_object.h"
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/sound_system.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/character.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "faded_transform.h"
#include "level_data_ids.h"
#include "sound_effect.h"
#include "sound_effect_id.h"

ObjectLink g_ratLoadLinks[] = { { 0, RAT_IDLE_MODEL_ID, offsetof(Rat, idleObject) } };
ObjectLink g_ratStartLinks[] = { { OBJECT_LINK_NO_START, RAT_AIM_SPOT_ID, offsetof(Rat, aimSpot) } };
RampProfile g_ratTurnRamp = { { 12.0f, 0.0f, 0.12f }, 0.0f };
// The rat's speed by its distance from the rat hole, within RAT_HOLE_APPROACH_DISTANCE of it.
PaddedQuadratic g_ratApproachCurve = { { 500.0f, 1.0f, 0.0f } };

// The attacks its aim spot answers to: Sly's own, but for Dive Collection's landing.
#define RAT_ATTACK_MASK (ATTACK_KIND_CANE | ATTACK_KIND_JUMP_ATTACK | ATTACK_KIND_DIVE)

// How near Sly scares an idle or wandering rat, and how far he must be before a hidden one comes out.
#define RAT_SCARE_RADIUS 300.0f
#define RAT_SAFE_RADIUS 600.0f
// How far ahead in time Sly's approach is judged.
#define RAT_THREAT_LOOKAHEAD 0.5f
// How near its wander point a rat must be to have arrived.
#define RAT_ARRIVAL_RADIUS 20.0f
#define RAT_HOLE_APPROACH_DISTANCE 500.0f
// How long a rat flees before it gives up.
#define RAT_FLEE_TIME_LIMIT 10.0f

// A rat is stuck when, this long after its state began, it shows the cycle's first frame and moves at less than this
// share of its speed on a floor. It then hops forward at another share of its speed.
#define RAT_WANDER_STUCK_DELAY 0.5f
#define RAT_WANDER_STUCK_SPEED_SHARE 0.1f
#define RAT_WANDER_HOP_SPEED_SHARE 0.7f
#define RAT_FLEE_STUCK_DELAY 0.7f
#define RAT_FLEE_STUCK_SPEED_SHARE 0.3f
#define RAT_FLEE_HOP_SPEED_SHARE 0.5f

// Returns when the rat squeaks next: about three seconds from now.
static inline f32 PickNextRatSoundTime()
{
    return RandomGaussian(g_gameClock.time + 3.0f, 1.0f, 2.5f);
}

void InitRat(Rat* self)
{
    InitCollider(self);
    self->idleTime.Set(0.5f, 1.0f);
    self->nextSoundTime = PickNextRatSoundTime();
    self->coinDropCount = COIN_DROP_ASSISTED;
}

// Loads the rat and sorts its frames into its two cycles.
void LoadRat(Rat* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    FindOrGroupTriggeredEffects(&self->catchEffect, self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_ratLoadLinks), g_ratLoadLinks);
    for (s32 id = RAT_WANDER_FRAME_FIRST_ID; id <= RAT_FRAME_LAST_ID; id++) {
        PlacedObject* frame = (PlacedObject*)FindDescendantById(self->world, id, self);
        if (frame) {
            StartAndDetachObject(frame);
            if (id < RAT_FLEE_FRAME_FIRST_ID) {
                self->wanderFrames[self->wanderFrameCount++] = frame;
            } else {
                self->fleeFrames[self->fleeFrameCount++] = frame;
            }
        }
    }
}

void StartRat(Rat* self)
{
    ResolveObjectLinks(self, ARRAY_COUNT(g_ratStartLinks), g_ratStartLinks);
    StartPlacedObject(self);
    self->state = RAT_STATE_NONE;
    SetRatState(self, RAT_STATE_WANDER);
    self->frameAdvancePos = self->worldPos;
}

void RegisterRat(Rat* self)
{
    RegisterCollider(self);
    AppendToList(&self->world->rats, self);
}

void UnregisterRat(Rat* self)
{
    UnregisterCollider(self);
    RemoveFromList(&self->world->rats, self);
}

// Copies the rat, keeping its own link in the world's list of rats.
void CopyRat(Rat* self, Rat* src)
{
    ListLink link = self->ratLink;
    CopyCollider(self, src);
    self->ratLink = link;
}

// Writes to out where the rat's hole is in the world now.
// Bug: a fleeing rat has no hole when none was near enough (ChooseRatHole), and this reads through the null.
static inline void GetRatHolePoint(Rat* self, Vec4* out)
{
    RatHole* hole = self->hole;
    TransformPointBetweenFrames(hole->parent, NULL, &hole->pos, out);
}

// Turns the rat each step toward the point it runs to, on the level; otherwise its spin dies out.
void StepRat(Rat* self, f32 dt)
{
    StepCollider(self, dt);
    Vec4 toGoal;
    Mat3 facing;
    switch (self->state) {
    case RAT_STATE_WANDER:
        Vu0::Q(toGoal) = Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos));
        toGoal.z = 0.0f;
        BuildBasisFromX(&toGoal, &facing);
        TurnColliderTowardRotation(self, dt, &facing, &g_ratTurnRamp.ramp);
        break;
    case RAT_STATE_FLEE: {
        Vec4 holePoint;
        GetRatHolePoint(self, &holePoint);
        Vu0::Q(toGoal) = Vu0::Sub(Vu0::Q(holePoint), Vu0::Q(self->worldPos));
        toGoal.z = 0.0f;
        BuildBasisFromX(&toGoal, &facing);
        TurnColliderTowardRotation(self, dt, &facing, &g_ratTurnRamp.ramp);
        break;
    }
    default:
        SteerColliderTowardRotation(self, NULL, NULL, &g_zeroVector, self->rotationSpring->gains, dt);
        break;
    }
}

// Returns the velocity of a hop: forward at a speed, and up at hopSpeed.
static inline u128 GetRatHopVelocity(Rat* self, f32 speed)
{
    return Vu0::MulXSum(Vu0::Q(self->worldRot.r[0]), Vu0::Scalar(speed), Vu0::Q(g_unitZVector), Vu0::LoadScalar(self->hopSpeed));
}

// Sends every other rat within neighborRadius fleeing too.
static inline void ScareNeighborRats(Rat* self)
{
    ListWalk rats(&self->world->rats);
    Rat* other;
    while ((other = NextInList<Rat>(&rats))) {
        if (self != other && Vu0::IsWithinDistance(other->worldPos, self->worldPos, self->neighborRadius)) {
            SetRatState(other, RAT_STATE_FLEE);
        }
    }
}

// Sets where the rat heads, to its wander point or its rat hole, and returns the speed for it: slower near the hole.
static inline f32 SetRatHeading(Rat* self, s32 state)
{
    f32 speed;
    if (state == RAT_STATE_WANDER) {
        Vu0::Q(self->heading) = Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos));
        speed = self->wanderSpeed;
    } else {
        speed = self->fleeSpeed;
        Vec4 holePoint;
        GetRatHolePoint(self, &holePoint);
        u128 toHole = Vu0::Sub(Vu0::Q(holePoint), Vu0::Q(self->worldPos));
        f32 dist = Vu0::ToFloat(Vu0::LengthXY(toHole));
        if (dist < RAT_HOLE_APPROACH_DISTANCE) {
            speed = MinF(self->fleeSpeed, g_ratApproachCurve.Eval(dist));
        }
        Vu0::Q(self->heading) = toHole;
    }
    return speed;
}

// Moves the rat between its states and sets its speed: Sly coming near sends it and its neighbors
// fleeing to a rat hole.
void UpdateRat(Rat* self, f32 dt)
{
    Vec4 toGoal;
    Controllable* threat = GetActiveControllable();
    UpdateCollider(self, dt);
    Vec4 threatPos;
    s32 state = self->state;
    if (threat) {
        u128 pos = Vu0::Q(threat->worldPos);
        Vu0::Q(threatPos) = Vu0::MulAddX(pos, Vu0::Q(threat->velocity), Vu0::Scalar(RAT_THREAT_LOOKAHEAD));
    }
    switch (state) {
    case RAT_STATE_IDLE:
    case RAT_STATE_WANDER:
    case RAT_STATE_FLEE:
        if (self->nextSoundTime < g_gameClock.time) {
            StartSoundEffect(SOUND_EFFECT_RAT_SQUEAK, NULL, self, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE,
                             1.0f, 0.0f, 0.0f, NULL, NULL);
            self->nextSoundTime = PickNextRatSoundTime();
        }
        break;
    }
    if (threat && (state == RAT_STATE_IDLE || state == RAT_STATE_WANDER)
        && Vu0::DistanceSquared(threatPos, self->worldPos) < RAT_SCARE_RADIUS * RAT_SCARE_RADIUS) {
        ScareNeighborRats(self);
        state = RAT_STATE_FLEE;
    } else {
        s32 contactEnd;     // not used
        switch (state) {
        case RAT_STATE_IDLE:
            if (self->stateEnd < g_gameClock.time) {
                state = RAT_STATE_WANDER;
            }
            break;
        // Hops forward when stuck on the ground.
        case RAT_STATE_WANDER: {
            s32 stuck = self->frame == 0 && self->stateStart + RAT_WANDER_STUCK_DELAY < g_gameClock.time
                && Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(self->velocity))) < self->wanderSpeed * RAT_WANDER_STUCK_SPEED_SHARE
                && FindColliderFloorContact(self, 0, &contactEnd) != NULL;
            if (stuck) {
                Vec4 hop;
                Vu0::Set(hop, GetRatHopVelocity(self, self->wanderSpeed * RAT_WANDER_HOP_SPEED_SHARE));
                self->descriptor()->setVelocity(self, &hop);
                break;
            }
            if (self->stateEnd < g_gameClock.time
                || Vu0::DistanceXYSquared(self->wanderPoint, self->worldPos) < RAT_ARRIVAL_RADIUS * RAT_ARRIVAL_RADIUS) {
                state = RAT_STATE_IDLE;
            }
            break;
        }
        // Hops forward when stuck; hides once inside the hole, or gives up after a time.
        case RAT_STATE_FLEE: {
            s32 stuck = self->frame == 0 && self->stateStart + RAT_FLEE_STUCK_DELAY < g_gameClock.time
                && Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(self->velocity))) < self->fleeSpeed * RAT_FLEE_STUCK_SPEED_SHARE
                && FindColliderFloorContact(self, 0, &contactEnd) != NULL;
            if (stuck) {
                Vec4 hop;
                Vu0::Set(hop, GetRatHopVelocity(self, self->fleeSpeed * RAT_FLEE_HOP_SPEED_SHARE));
                self->descriptor()->setVelocity(self, &hop);
                break;
            }
            if (self->stateEnd < g_gameClock.time) {
                state = RAT_STATE_WANDER;
                break;
            }
            if (self->hole && IsPointInsideZoneShape(self->hole, &self->worldPos)) {
                state = RAT_STATE_HIDDEN;
            }
            break;
        }
        case RAT_STATE_CAUGHT:
            break;
        // Comes out after its time, once Sly is far enough away.
        case RAT_STATE_HIDDEN:
            if (self->stateEnd < g_gameClock.time && threat
                && RAT_SAFE_RADIUS * RAT_SAFE_RADIUS < Vu0::DistanceSquared(self->worldPos, threat->worldPos)) {
                // Waits longer while Sly still scares one of the rats outside.
                // Bug: tests this rat's own distance for each, which was just found safe.
                s32 anyScared = 0;
                ListWalk rats(&self->world->rats);
                while (NextInList<Rat>(&rats)) {
                    if (Vu0::DistanceSquared(self->worldPos, threat->worldPos) < RAT_SCARE_RADIUS * RAT_SCARE_RADIUS) {
                        anyScared = 1;
                        break;
                    }
                }
                if (anyScared) {
                    self->stateEnd = g_gameClock.time + RandomFloatInRange(0.2f, 3.0f);
                } else {
                    state = RAT_STATE_WANDER;
                }
            } else {
                StopObject(self);
            }
            break;
        }
    }
    SetRatState(self, state);
    switch (state) {
    case RAT_STATE_WANDER:
    case RAT_STATE_FLEE: {
        f32 speed = SetRatHeading(self, state);
        // Full speed facing the goal, none facing away or sideways.
        toGoal = self->heading;
        Vu0::Q(toGoal) = Vu0::Normalize(Vu0::Q(toGoal));
        f32 facing = ClampBetween(Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->worldRot.r[0]), Vu0::Q(toGoal))), 0.0f, 1.0f);
        self->currentSpeed = facing * speed;
        ResetRootRestFrames(self);
        break;
    }
    case RAT_STATE_IDLE:
    case RAT_STATE_CAUGHT:
    case RAT_STATE_HIDDEN:
        self->currentSpeed = 0.0f;
        break;
    }
}

// Sets the rat's grip on the ground, which is firmer when it is not wandering.
void ComputeRatContactMaterial(Rat* self, BodyContact* contact)
{
    if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(g_unitZVector), Vu0::Q(contact->normal))) > FLOOR_MIN_NORMAL_Z) {
        if (self->state == RAT_STATE_WANDER) {
            contact->friction = 3.0f;
        } else {
            contact->friction = 5.0f;
        }
        contact->bounce = 0.1f;
    }
}

// Makes the rat run: its side of a floor contact moves backward at its speed, so that friction drives it forward.
void ResolveRatContact(Rat* self, BodyContact* contact, s32 index)
{
    ContactEnd* end = &contact->end[index];
    if (contact->normal.z * g_contactSideSigns[index] < FLOOR_MIN_NORMAL_Z) {
        return;
    }
    if (self->currentSpeed > 0.0001f) {
        Vec4 push;
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(self->worldRot.r[0]), Vu0::Scalar(-self->currentSpeed));
        Vu0::Q(push) = Vu0::Sub(Vu0::Q(push), Vu0::MulX(Vu0::Q(self->worldRot.r[2]),
                                                        Vu0::Dot(Vu0::Q(push), Vu0::Q(self->worldRot.r[2]))));
        Vu0::Q(end->velocity) = Vu0::Add(Vu0::Q(push), Vu0::Q(end->velocity));
    }
}

// Returns whether the rat has moved a distance since its cycle last turned.
static inline s32 HasRatMovedFrame(Rat* self, f32 distance)
{
    u128 moved = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->frameAdvancePos));
    return distance * distance < Vu0::ToFpuFloat(Vu0::Dot(moved, moved));
}

// Turns the rat's cycle of count frames to the next one.
static inline void AdvanceRatFrame(Rat* self, s32 count)
{
    self->frame = (self->frame + 1) % count;
    self->frameAdvancePos = self->worldPos;
}

// Draws the frame of the rat's state. The cycles of the running rat advance as it covers ground.
void DrawRatTree(Rat* self, Camera* camera, FadedTransform* parentTransform)
{
    FadedTransform transform;
    PlacedObject* shown;
    if (self->state == RAT_STATE_HIDDEN || (self->flags & PLACED_FLAG_HIDDEN)) {
        return;
    }
    BuildPlacedObjectTransform(self, parentTransform, &transform);
    switch (self->state) {
    case RAT_STATE_IDLE:
        shown = self->idleObject;
        shown->descriptor()->drawTree(shown, camera, &transform);
        break;
    case RAT_STATE_WANDER:
        if (HasRatMovedFrame(self, self->wanderFrameDistance)) {
            AdvanceRatFrame(self, self->wanderFrameCount);
        }
        shown = self->wanderFrames[self->frame];
        shown->descriptor()->drawTree(shown, camera, &transform);
        break;
    case RAT_STATE_FLEE:
        if (HasRatMovedFrame(self, self->fleeFrameDistance)) {
            AdvanceRatFrame(self, self->fleeFrameCount);
        }
        shown = self->fleeFrames[self->frame];
        shown->descriptor()->drawTree(shown, camera, &transform);
        break;
    }
}

// Any hit catches the rat and sets off its effects where it was hit.
s32 HandleRatObjectEvent(Rat* self, ObjectEvent* event)
{
    if (self->state != RAT_STATE_CAUGHT) {
        SetRatState(self, RAT_STATE_CAUGHT);
        if (self->catchEffect) {
            TriggerEffectAtPointAlong(self->catchEffect, &event->pos, &event->velocity);
        }
    }
    return 1;
}

// Picks the rat hole to flee to, of those within neighborRadius: the one whose way there stays farthest from Sly,
// or the nearest of those that lead straight away from him.
void ChooseRatHole(Rat* self)
{
    if (!GetActiveControllable()) {
        return;
    }
    f32 bestAlong;
    f32 bestLength;
    RatHole* best = NULL;
    f32 bestDist = 0.0f;
    ListWalk holes(&self->world->ratHoles);
    RatHole* hole;
    while ((hole = NextInList<RatHole>(&holes))) {
        Vec4 point;
        TransformPointBetweenFrames(hole->parent, NULL, &hole->pos, &point);
        s32 far = self->neighborRadius * self->neighborRadius < Vu0::DistanceSquared(point, self->worldPos);
        if (!far) {
            f32 along;
            f32 dist;
            // How far Sly is from the way to the hole, and where along it he is nearest.
            MeasurePointToSegment(&GetActiveControllable()->worldPos, &self->worldPos, &point, &along, &dist);
            f32 length = Vu0::Distance(point, self->worldPos);
            if (bestDist < dist || (along < 0.0001f && bestAlong < 0.0001f && length < bestLength)) {
                bestAlong = along;
                bestDist = dist;
                best = hole;
                bestLength = length;
            }
        }
    }
    self->hole = best;
}

// Takes the rat out of play in its rat hole, or puts it back there clear of what stands by.
void SetRatHidden(Rat* self, s32 hidden)
{
    if (hidden != 0) {
        RemoveFromList(&self->world->rats, self);
        self->aimSpot->desc->removeFromParent(self->aimSpot);
    } else {
        Vec4 holePoint;
        AppendToList(&self->world->rats, self);
        self->aimSpot->desc->addToParent(self->aimSpot);
        GetRatHolePoint(self, &holePoint);
        PlaceColliderClearOfContacts(self, &holePoint, &g_unitZVector);
    }
    SetColliderPartListed(self, hidden == 0);
    ListWalk parts(&self->parts);
    Collider* part;
    while ((part = NextInList<Collider>(&parts))) {
        SetColliderPartListed(part, hidden == 0);
    }
    StopObject(self);
}

void SetRatState(Rat* self, s32 state)
{
    if (self->state == state) {
        return;
    }
    if (self->state == RAT_STATE_HIDDEN) {
        SetRatHidden(self, 0);
        self->hole = NULL;
    }
    self->aimSpot->attackMask = RAT_ATTACK_MASK;
    self->stateEnd = g_gameClock.time;
    switch (state) {
    case RAT_STATE_IDLE:
        self->stateEnd += self->idleTime.Random();
        self->frame = 0;
        self->frameAdvancePos = self->worldPos;
        break;
    case RAT_STATE_WANDER: {
        Vec4 offset;
        f32 angle = RandomFloatInRange(0.0f, TWO_PI);
        f32 radius = RandomFloatInRange(0.0f, self->wanderRadius);
        ComputePolarOffset(&offset, angle, radius, 0.0f);
        Vu0::Q(self->wanderPoint) = Vu0::Add(Vu0::Q(self->initialPos), Vu0::Q(offset));
        self->frame = 0;
        self->stateEnd += RandomFloatInRange(3.0f, 5.0f);
        break;
    }
    case RAT_STATE_FLEE:
        ChooseRatHole(self);
        self->stateEnd += RAT_FLEE_TIME_LIMIT;
        self->frame = 0;
        break;
    case RAT_STATE_CAUGHT:
        PlaySoundEffectAt(SOUND_EFFECT_CRITTER_HIT, &self->worldPos);
        DropRewardPickups(&g_assistController, &self->worldPos, self->coinDropCount, self->coinDropSkipsAssist);
        self->desc->removeFromParent(self);
        break;
    case RAT_STATE_HIDDEN:
        SetRatHidden(self, 1);
        self->stateEnd += RandomFloatInRange(3.0f, 15.0f);
        break;
    }
    self->state = state;
    self->stateStart = g_gameClock.time;
}

void RegisterRatHole(RatHole* self)
{
    RegisterObject(self);
    AppendToList(&self->world->ratHoles, self);
}

void UnregisterRatHole(RatHole* self)
{
    UnregisterObject(self);
    RemoveFromList(&self->world->ratHoles, self);
}
