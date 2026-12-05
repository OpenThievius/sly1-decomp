// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "attack_kind.h"
#include "player_state.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "on_off_object.h"
#include "game_clock.h"
#include "guard_squad.h"
#include "agent_state.h"
#include "attachment.h"
#include "shapes.h"
#include "vu0.h"
#include "globals.h"
#include "game_progress.h"
#include "pad_record.h"
#include "ramp_profile.h"
#include "fpu.h"
#include "object_finder.h"
#include "point_object.h"
#include "path_curve_object.h"
#include "transform_object.h"
#include "listed_collision_part.h"
#include "functions/collider_contact.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/object_gatherer.h"
#include "functions/on_off_object.h"
#include "functions/oscillator.h"
#include "functions/path_curve.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_aim.h"
#include "functions/player_link.h"
#include "functions/player_request.h"
#include "functions/player_state2.h"
#include "functions/point_graph.h"
#include "functions/target_lists.h"
#include "functions/turning_collider.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "functions/curve_segment.h"

struct __attribute__((aligned(16))) OnOffDefaultsBlock { f32 f[36]; };

// What a target cost search passes to its scorer: the player, the target, and the record at
// +0x10 the scorer hands on.
struct TargetCostContext { Player* player; BaseObject* target; u8 pad08[0x10 - 8]; Vec4 point; };
// What ScoreRailAt and the point/curve scorers place: the landing point (and a rail's step).
struct ObjectPlacementScore { u8 point[0x10]; u8 step[0x10]; f32 result; };
struct PointPlacementScore { u8 point[0x10]; f32 result; };

// What ScoreTargetPathAt reads: the player, the frame the point is in, and the point.
// ScorePlayerLeapToPoint also takes a float in $f12 (it reads $f12 at entry); ScoreTargetPathAt
// passes its own float parameter straight through.
struct PathScoreArgs { Player* self; BaseObject* frame; u8 pad08[8]; Vec4 point; };

// What ScoreTargetPathNearest reads: the player and the target vector.
struct PathScoreContext {
    Player* self;
    TargetVector* target;
};

struct PathScoreFrame {
    Vec4 point;
    PathScoreArgs args;
    f32 score;
};

typedef f32 (*MinimumFn)(void* ctx, f32 x);

struct TargetSpanHit {
    Vec4 point;
    u8 pad10[0x34];
    f32 exitTime;
    u8 pad48[0x28];
};

// What a cost search hands its scorer: the player, the target, and the point at +0x10.
struct CostContext { Player* self; void* target; u8 pad08[8]; Vec4 v; };

// The phase clip a player's sub-states 0x11 and 0x14 advance (+0x2230): its clip, whose length
// is at +0x34, the time and the speed.
struct PhaseClip {
    u8 pad00[0x34];
    f32 length;             // 0x34
};
struct PhasePlayer {
    u8 pad00[8];
    PhaseClip* clip;        // 0x08
    u8 pad0C[0x14 - 0x0C];
    f32 time;               // 0x14
    f32 speed;              // 0x18
};

struct TargetProbe { u8 pad0[4]; s32 active; f32 radius; u8 pad0C[4]; Vec4 point; Vec4 end; };

extern f32 g_soundEffect7EVolume;
extern s32 g_codeChecksumFailed;
extern f32 g_phaseTimeOffset;

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void FindLocalMinimum(MinimumFn fn, void* ctx, f32 x, f32 step, f32 lo, f32 hi, f32* outX, f32* outY);
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance);
void SetPlayerOnOffPhase(Player* self, s32 phase);

// The kinds of target ChooseNearbyPlayerTarget and ChoosePlayerTargetByCost weigh against each other.
enum PlayerTargetKind {
    PLAYER_TARGET_KIND_NONE = -1,
    PLAYER_TARGET_KIND_CURVE = 0,   // a target curve (TargetCurve)
    PLAYER_TARGET_KIND_POINT = 1,   // a target point's circle (TargetPoint)
    PLAYER_TARGET_KIND_PART = 2,    // a collision part's ring (ListedCollisionPart)
    PLAYER_TARGET_KIND_SPIRE = 3,   // a spire (ListedPointObject)
    PLAYER_TARGET_KIND_RAIL = 4,    // a rail (Rail)
    PLAYER_TARGET_KIND_VAULT = 5,   // the level's vault
    PLAYER_TARGET_KIND_HOOK = 6,    // a hook (HookSpot)
    PLAYER_TARGET_KIND_CLIMB = 7,   // a target vector to climb (TargetVector)
};

#define OBJECT_CLASS_HOOK 0x76          // HookSpot
#define OBJECT_CLASS_GUARD_SQUAD 0x89   // GuardSquad
#define MAX_GUARD_SQUADS 64
#define SOUND_TARGET_NOT_FOUND 0x7E     // played when a leap finds no target [inference]

// The flags of AddPlayerObjectContacts: an axis held always, or only while the player is on the
// near side of it (a floor along that axis). The axes are the frame of the contact's direction.
enum PlayerContactAxes {
    PLAYER_CONTACT_HOLD_X = 0x01,
    PLAYER_CONTACT_HOLD_Y = 0x02,
    PLAYER_CONTACT_HOLD_Z = 0x04,
    PLAYER_CONTACT_FLOOR_X = 0x08,
    PLAYER_CONTACT_FLOOR_Y = 0x10,
    PLAYER_CONTACT_FLOOR_Z = 0x20,
    // On a spire: held in place across the ground, standing on top.
    PLAYER_CONTACT_SPIRE = PLAYER_CONTACT_HOLD_X | PLAYER_CONTACT_HOLD_Y | PLAYER_CONTACT_FLOOR_Z,
    // On a rail: held across the rail, free along it, standing on top.
    PLAYER_CONTACT_RAIL = PLAYER_CONTACT_HOLD_Y | PLAYER_CONTACT_FLOOR_Z,
    // At a rail's end: also stopped from walking off the end.
    PLAYER_CONTACT_RAIL_END = PLAYER_CONTACT_RAIL | PLAYER_CONTACT_FLOOR_X,
};

// Player::onOffPhase while sneaking forward along a target, by how the player moves.
enum SneakPhase {
    SNEAK_PHASE_FAST = 0,       // moving faster than 45
    SNEAK_PHASE_BACKWARD = 1,   // drifting back (heading velocity y below -20) [inference]
    SNEAK_PHASE_FORWARD = 2,    // drifting ahead (heading velocity y above 20) [inference]
    SNEAK_PHASE_STILL = 3,      // not moving
};

// The file's .data, in retail's order.
float g_targetSearchLimit = 150.0f;
float g_targetPathEdgeInset = 50.0f;
float g_targetReach = 250.0f;
float g_farTargetDistance = 1000.0f;
float g_targetCostWeight = 1.25f;
float g_leapGapCostWeight = 2.0f;
float g_vaultUseDistance = 250.0f;
float g_pathEdgeRampTime = 0.200000003f;
float g_targetMaxCost = 2500.0f;
float g_placementTargetBias = -250.0f;
f32 g_railTargetBias = 0;
f32 g_hookTargetBias = 0;
float g_nearestPathTargetBias = 1250.0f;
float g_curveTargetBias = 500.0f;
float g_pointTargetBias = 500.0f;
f32 g_repeatTargetPenalty = 1e+03f;
float g_pointSearchStep = 100.0f;
float g_curveSearchStep = 100.0f;
float g_sneakApproachRampTime = 0.300000012f;
float g_driveSpeedThreshold = 25.0f;
float g_sneakStickGain = 1.5f;
float g_contextEnterTurnLimit = 0.25f;
float g_invisibleMoveStickScale = 0.5f;
float g_railEdgeRampTime = 0.200000003f;
OnOffDefaultsBlock g_onOffObjectDefaults = {
    { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
      -225.0f, 1.0f, 0.0f, 0.0f, 20.0f, 1.0f, 0.0f, 0.0f,
      -3.40282347e+38f, 3.40282347e+38f, -3.40282347e+38f, 3.40282347e+38f, -3.40282347e+38f, 3.40282347e+38f,
      0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f }
};
float g_railSpeedRamp[3] = {2500.0f, 0.0f, 1.0f};

// Chooses the Circle move: the nearest of the target curves, points, parts, hooks and target
// vectors (and the vault once every clue bottle is found), or target if given; with nothing near,
// invisibility when Sly has it. It sets the matching target fields and aim mode, gives the
// sub-state to enter (PLAYER_SUBSTATE_CONTEXT_ENTER or CONTEXT_IDLE) and the PlayerContextMode in
// *contextMode; -1 when there is no move.
s32 ChooseNearbyPlayerTarget(Player* self, void* target, s32* contextMode)
{
    Vec4 localPos;
    Vec4 nearest;
    f32 curveT;
    f32 vectorT;
    s32 kind = PLAYER_TARGET_KIND_NONE;
    f32 best = target != 0 ? -3.40282347e+38f : g_targetSearchLimit;
    HookSpot* hookSpot;
    TargetCurve* curve;
    ListedCollisionPart* part;
    TargetPoint* point;
    TargetVector* vector;
    Vault* targetVault;
    f32 curveU;
    f32 vectorU;
    f32 dist;

    // Each kind's distance from the player; a nearer one (or the given target) replaces the best.
    for (TargetCurve* candidateCurve = (TargetCurve*)g_targetCurveList.head; candidateCurve != 0; candidateCurve = *(TargetCurve**)&candidateCurve->link) {
        TransformPointBetweenFrames(0, (PlacedObject*)candidateCurve->parent, &self->worldPos, &localPos);
        PathCurve* shape = candidateCurve->curve;
        if (shape->vt->findNearestPoint != 0) {
            shape->vt->findNearestPoint(shape, &localPos, 0, &nearest, 0, 0, &curveT);
        }
        f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(localPos), Vu0::Q(nearest))));
        if (distance < best || candidateCurve == target) {
            curveU = curveT;
            best = best <? distance;
            curve = candidateCurve;
            kind = PLAYER_TARGET_KIND_CURVE;
        }
    }
    for (TargetPoint* candidatePoint = (TargetPoint*)g_targetPointList.head; candidatePoint != 0; candidatePoint = *(TargetPoint**)&candidatePoint->link) {
        ConvertPositionToWorld(candidatePoint, &localPos);
        dist = Vu0::Distance(localPos, self->worldPos);
        dist = __builtin_fabsf(dist - candidatePoint->circleRadius);
        if (dist < best || candidatePoint == target) {
            best = best <? dist;
            point = candidatePoint;
            kind = PLAYER_TARGET_KIND_POINT;
        }
    }
    for (ListedCollisionPart* candidatePart = (ListedCollisionPart*)g_partList.head; candidatePart != 0; candidatePart = *(ListedCollisionPart**)&candidatePart->listLink) {
        dist = Vu0::Distance(candidatePart->worldPos, self->worldPos);
        dist = __builtin_fabsf(dist - candidatePart->ringRadius);
        if (dist < best || candidatePart == target) {
            part = candidatePart;
            best = best <? dist;
            kind = PLAYER_TARGET_KIND_PART;
        }
    }
    // Hooks and target vectors count from the edge of the cane's reach, and only within it.
    for (AimSpot* spot = (AimSpot*)g_aimSpotList.list.head; spot != 0; spot = *(AimSpot**)&spot->link) {
        if (spot != self->previousBoundObject && (spot->attackMask & ATTACK_KIND_HOOK) && (target == 0 || spot == target) && IsObjectOfKind(spot, OBJECT_CLASS_HOOK) != 0) {
            GetObjectWorldPosition(spot, &localPos);
            f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(localPos), Vu0::Q(self->worldPos)))) - g_targetReach;
            if (distance < (best <? 0.0f) || spot == target) {
                best = best <? distance;
                hookSpot = (HookSpot*)spot;
                kind = PLAYER_TARGET_KIND_HOOK;
            }
        }
    }
    for (TargetVector* candidateVector = (TargetVector*)g_targetVectors.list.head; candidateVector != 0; candidateVector = *(TargetVector**)&candidateVector->link) {
        TransformPointBetweenFrames(0, (PlacedObject*)candidateVector->parent, &self->worldPos, &localPos);
        PathCurve* shape = candidateVector->curve;
        if (shape->vt->findNearestPoint != 0) {
            shape->vt->findNearestPoint(shape, &localPos, 0, &nearest, 0, 0, &vectorT);
        }
        TransformPointBetweenFrames((PlacedObject*)candidateVector->parent, 0, &nearest, &nearest);
        f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(nearest), Vu0::Q(self->worldPos)))) - g_targetReach;
        if (distance < (best <? 0.0f) || candidateVector == target) {
            distance = best <? distance;
            vectorU = vectorT;
            vector = candidateVector;
            best = distance;
            kind = PLAYER_TARGET_KIND_CLIMB;
        }
    }
    World* world = self->world;
    s32 bottlesFound = g_currentLevel->clueBottlesFound;
    // The vault becomes the target once every clue bottle is found, unless it is the last vault
    // and the story is not finished, when Sly is near its use object or already aims at it.
    Vault* vault = world->vault;
    if (vault != 0 && bottlesFound >= world->clueBottleCount && IsLastVaultLocked(vault->reward) == 0) {
        GetObjectWorldPosition(self->world->vault->useObject, &localPos);
        dist = Vu0::Distance(localPos, self->worldPos);
        if (dist < g_vaultUseDistance || self->world->vault == target) {
            kind = PLAYER_TARGET_KIND_VAULT;
            targetVault = self->world->vault;
        }
    }
    s32 substate;
    // Point the player at the winner and enter the matching context mode.
    switch (kind) {
    case PLAYER_TARGET_KIND_CURVE:
        *contextMode = curve->sneakMode;
        substate = PLAYER_SUBSTATE_CONTEXT_ENTER;
        self->targetCurve = curve;
        self->targetCurvePos = curveU;
        break;
    case PLAYER_TARGET_KIND_POINT:
        *contextMode = point->sneakMode;
        substate = PLAYER_SUBSTATE_CONTEXT_ENTER;
        self->targetPoint = point;
        break;
    case PLAYER_TARGET_KIND_PART:
        *contextMode = PLAYER_CONTEXT_MODE_SNEAK_REVERSED;
        substate = PLAYER_SUBSTATE_CONTEXT_ENTER;
        self->heldObject = part;
        break;
    case PLAYER_TARGET_KIND_HOOK:
        self->boundObject = hookSpot;
        self->aimTarget = hookSpot;
        self->aimCurve = 0;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        *contextMode = PLAYER_CONTEXT_MODE_REACH;
        substate = PLAYER_SUBSTATE_CONTEXT_IDLE;
        break;
    case PLAYER_TARGET_KIND_CLIMB:
        self->aimCurve = vector;
        self->aimCurvePos = vectorU;
        self->boundObject = 0;
        self->aimTarget = 0;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        *contextMode = PLAYER_CONTEXT_MODE_REACH;
        substate = PLAYER_SUBSTATE_CONTEXT_IDLE;
        break;
    case PLAYER_TARGET_KIND_VAULT:
        *contextMode = PLAYER_CONTEXT_MODE_VAULT;
        substate = PLAYER_SUBSTATE_CONTEXT_IDLE;
        self->targetSwitch = targetVault;
        break;
    default:
        if (GetUsableVaultRewards() & (VAULT_REWARD_INVISIBILITY | VAULT_REWARD_INVISIBLE_MOVE)) {
            *contextMode = PLAYER_CONTEXT_MODE_INVISIBLE;
            substate = PLAYER_SUBSTATE_CONTEXT_IDLE;
        } else {
            *contextMode = PLAYER_CONTEXT_MODE_NONE;
            substate = -1;
        }
        break;
    }
    return substate;
}

static inline f32 MinF(f32 a, f32 b) { return b <? a; }

// Target costs past every real one: a reachable arc is capped at TARGET_COST_CAP, an unreachable
// target costs TARGET_COST_UNREACHABLE plus its height miss (so the nearest miss still ranks).
#define TARGET_COST_CAP 1000000.0f
#define TARGET_COST_UNREACHABLE 1010000.0f
// The most of the target's own motion an arc's end point leads by, in seconds.
#define TARGET_MAX_LEAD_TIME 0.15f
// The leap-time search a hook or climb target takes: from 0.5 s in 0.25 s steps, within 0.25-3 s.
#define LEAP_TIME_GUESS 0.5f
#define LEAP_TIME_STEP 0.25f
#define LEAP_TIME_MIN 0.25f
#define LEAP_TIME_MAX 3.0f
// The place searches along a climbing path and a target curve keep this far from the ends.
#define CLIMB_SEARCH_STEP 100.0f
#define CLIMB_EDGE_INSET 50.0f
#define CURVE_EDGE_INSET 30.0f
// The landing pose stands this far above the leap's end point; hook and climb end points are
// lowered by it first, so the pose is at the grab point itself [inference].
#define LANDING_POSE_RISE 75.0f
// TargetCurve::openEnds: the ends the player may leave the curve by.
#define TARGET_CURVE_OPEN_START 1
#define TARGET_CURVE_OPEN_END 2
// Sneaking: the smallest stick push that moves sideways, and the speeds that pick the camera phase.
#define SNEAK_STICK_DEAD_ZONE 0.2f
#define SNEAK_FAST_SPEED 45.0f
#define SNEAK_DRIFT_SPEED 20.0f
// Player::pathStickSide on a rail: the way the stick holds the player, as on a path.
#define PATH_STICK_NONE (-1)
#define PATH_STICK_FORWARD 0
#define PATH_STICK_BACKWARD 1
#define PATH_STICK_RELEASE 0.25f        // a stick level under this lets the way go
#define PATH_STICK_TURN_COSINE 0.7f     // pushing back along the way past this turns round
#define PATH_STICK_PRESS 0.35f          // a stick push past this picks a way
// AddTargetObstructionCost: the arc's walk step in seconds, and how near the arc's end (and the
// point after it) a hit may be and still not block it.
#define OBSTRUCTION_TIME_STEP 0.1f
#define OBSTRUCTION_END_SLACK 100.0f
#define OBSTRUCTION_AFTER_SLACK 50.0f
#define RAIL_FOOT_LIFT 5.0f             // the foot lift the rail's foot probes measure with

// Scores landing on a moving target: when the player can reach the point's height, it builds a
// Hermite arc from the player to the point and the cost is the arc's horizontal length (at most
// TARGET_COST_CAP); when it cannot, the time is the fall time and the cost TARGET_COST_UNREACHABLE
// less the height reached. Also gives the end point and velocity.
void ScorePlayerTargetPlacement(Player* self, Vec4* point, BaseObject* frame, Vec4* start, Vec4* extra, f32* outTime, f32* outCost, Vec4* outPoint, Vec4* outVel)
{
    Vec4 vel;
    Vec4 reach;
    Vec4 startVelocity;
    Vec4 endVelocity;
    Vec4 lead;
    f32 arrival;
    // Out of reach: the cost grows with how far short of the point's height the fall ends.
    ComputeObjectMotionInFrame((PlacedObject*)frame, 0, start, &vel, 0, 0, 0);
    if (SolveArrivalTimeAtHeight(self, (Vec4*)self->probeVertex, point, start, &vel, &arrival) == 0) {
        f32 rise = point->z - vel.z;
        f32 gravity = self->gravity.z;
        f32 apexTime = -rise / gravity;
        f32 fallTime = apexTime >? 0.0f;
        f32 shortfall = ((Vec4*)self->probeVertex)->z - start->z + (gravity * (fallTime * 0.5f) * fallTime + rise * fallTime);
        if (outTime != 0) {
            *outTime = fallTime;
        }
        if (outCost != 0) {
            *outCost = TARGET_COST_UNREACHABLE - shortfall;
        }
        return;
    }
    // In reach: where the point will be (led by at most TARGET_MAX_LEAD_TIME of its motion), and
    // the arc's length as the cost.
    Vu0::Set(lead, Vu0::FromFloat(MinF(arrival, TARGET_MAX_LEAD_TIME)));
    Vu0::Set(reach, Vu0::MulAddX(Vu0::Q(*start), Vu0::Q(vel), Vu0::Q(lead)));
    if (extra != 0) {
        *(Vu0::Vec*)&vel = Vu0::Add(Vu0::Vec::Of(vel), Vu0::Vec::Of(*extra));
    }
    if (outTime != 0) {
        *outTime = arrival;
    }
    if (outCost != 0) {
        // The arc's length by the trapezoid rule over its start and end speeds across the ground.
        EvaluateHermiteVectorSegment(arrival, 0.0f, 1.0f, (const Vec4*)self->probeVertex, point, &reach, &vel, 0, 0, &startVelocity);
        f32 startSpeed = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(startVelocity), Vu0::Q(startVelocity))));
        EvaluateHermiteVectorSegment(arrival, arrival, 1.0f, (const Vec4*)self->probeVertex, point, &reach, &vel, 0, 0, &endVelocity);
        f32 endSpeed = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(endVelocity), Vu0::Q(endVelocity))));
        *outCost = ((startSpeed + endSpeed) * (arrival * 0.5f)) <? TARGET_COST_CAP;
    }
    if (outPoint != 0) {
        *outPoint = reach;
    }
    if (outVel != 0) {
        *outVel = vel;
    }
}

// A value clamped to [lo, hi]; returned from an inline, the three outcomes are one value.
static inline f32 ClampBetween(f32 v, f32 lo, f32 hi)
{
    if (v < lo) {
        return lo;
    }
    if (hi < v) {
        return hi;
    }
    return v;
}

// Works out where the player is put on a rail at time t: the point (in outPoint, in the world)
// and the step along the rail's direction in outStep, which follows the stick (its heading and
// length) projected on the direction and is clamped by two ramps that start at the rail's two
// ends.
void PlaceOnRail(Player* self, Rail* node, Vec4* outPoint, Vec4* outStep, f32 t)
{
    Vec4 localPoint;
    Vec4 localDir;
    Vec4 worldPoint;
    Vec4 worldDir;
    Vec4 stick;
    RampProfile edgeRamp;
    f32 lo;
    f32 hi;
    PathCurve* curve = node->curve;
    // The rail's point and direction at t, in the world.
    if (curve->vt->sampleAtTime != 0) {
        curve->vt->sampleAtTime(curve, t, &localPoint, &localDir);
    }
    TransformPointBetweenFrames((PlacedObject*)node->parent, 0, &localPoint, &worldPoint);
    TransformDirectionBetweenFrames((PlacedObject*)node->parent, 0, &localDir, &worldDir);
    // The stick's push along the rail, kept to what the walk can stop in before either end.
    ComputePolarOffset((Vec3*)&stick, self->stickHeading, Vu0::ToFloat(Vu0::Length(Vu0::Q(self->railItems[1].velocity))) * self->stickLevel, 0.0f);
    f32 along = Vu0::ToFloat(Vu0::Dot(Vu0::Q(stick), Vu0::Q(worldDir)));
    PathCurve* lengthCurve = node->curve;
    f32 distance = lengthCurve->vt->lengthAtTime(lengthCurve, t);
    // Slowing to the rail's end speed over g_pathEdgeRampTime as the walk nears an end.
    edgeRamp.endSpeed = -self->railItems[0].velocity.x;
    edgeRamp.maxSpeed = -self->railItems[1].velocity.x;
    edgeRamp.rampTime = g_pathEdgeRampTime;
    ApproachValueWithRamp(distance, g_targetPathEdgeInset, g_gameClock.dt, &edgeRamp, &lo);
    PathCurve* endCurve = node->curve;
    ApproachValueWithRamp(distance, endCurve->vt->endLength(endCurve) - g_targetPathEdgeInset, g_gameClock.dt, &edgeRamp, &hi);
    *outPoint = worldPoint;
    f32 clamped = ClampBetween(along, lo, hi);
    Vu0::Q(*outStep) = Vu0::MulX(Vu0::Q(worldDir), Vu0::Scalar(clamped));
}

// The score of landing on a rail at time t: places the player on the rail and rates the landing
// (ScorePlayerTargetPlacement).
f32 ScoreRailAt(TargetCostContext* self, f32 t)
{
    ObjectPlacementScore score;
    PlaceOnRail(self->player, (Rail*)self->target, (Vec4*)score.point, (Vec4*)score.step, t);
    ScorePlayerTargetPlacement(self->player, &self->point, self->target->parent, (Vec4*)score.point, (Vec4*)score.step, 0, &score.result, 0, 0);
    return score.result;
}

// Same as ScoreRailAt for a target point at parameter t.
f32 ScoreTargetPointAt(TargetCostContext* self, f32 t)
{
    PointPlacementScore score;
    PlaceOnTargetPoint((TargetPoint*)self->target, (Vec4*)score.point, 0, t);
    ScorePlayerTargetPlacement(self->player, &self->point, self->target->parent, (Vec4*)score.point, 0, 0, &score.result, 0, 0);
    return score.result;
}

// Same as ScoreRailAt for a target curve at parameter t.
f32 ScoreTargetCurveAt(TargetCostContext* self, f32 t)
{
    PointPlacementScore score;
    PlaceOnTargetCurve((TargetCurve*)self->target, (Vec4*)score.point, 0, t);
    ScorePlayerTargetPlacement(self->player, &self->point, self->target->parent, (Vec4*)score.point, 0, 0, &score.result, 0, 0);
    return score.result;
}

// v made unit length, or fallback when shorter than 0.0001; returns its length.
static inline f32 NormalizeVector(Vec4& v, const Vec4& fallback)
{
    u128 len = Vu0::Length(Vu0::Q(v));
    if (Vu0::ToFloat(len) < 0.0001f) {
        v = fallback;
    } else {
        Vu0::Set(v, Vu0::DivX(Vu0::Q(v), len));
    }
    return Vu0::ToFloatMoved(len);
}

// Scores a leap of time t to a point on an object (where it will be at t) against the player's
// place under gravity: within the reach g_targetReach the cost is the miss distance less the reach,
// too far above or below it is the height plus TARGET_COST_UNREACHABLE, otherwise it follows the
// sideways acceleration that closes the gap. It also gives the leap's end point and velocity.
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
void ScorePlayerLeapToPoint(Player* self, BaseObject* frame, f32 t, Vec4* point, f32* outCost, Vec4* outPoint, Vec4* outVel)
{
    Vec4 fallPos;
    Vec4 targetPos;
    Vec4 toTarget;
    Vec4 sideAccel;
    Vec4 vel;
    // Where the player's fall puts it at t, and where the point will be then.
    Vu0::Set(fallPos, Vu0::MulAddX2(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(t), Vu0::Q(self->gravity), Vu0::Scalar(t * (t * 0.5f))));
    targetPos = *point;
    TransformPointAtTime((PlacedObject*)frame, 0, t, &targetPos, 0, 0, 0);
    Vu0::Set(toTarget, Vu0::Sub(Vu0::Q(targetPos), Vu0::Q(fallPos)));
    // Already within reach of the cane: the plain fall does.
    f32 reach = g_targetReach;
    f32 distanceSquared = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(toTarget), Vu0::Q(toTarget)));
    if (distanceSquared < reach * reach) {
        if (outCost != 0) {
            *outCost = Fpu::Sqrt(distanceSquared) - reach;
        }
        if (outPoint != 0) {
            *outPoint = fallPos;
        }
        if (outVel != 0) {
            Vu0::Q(*outVel) = Vu0::MulAddX(Vu0::Q(self->velocity), Vu0::Q(self->gravity), Vu0::Scalar(t));
        }
        return;
    }
    // Too far above or below to reach.
    f32 heightGap = __builtin_fabsf(toTarget.z);
    if (reach < heightGap || t == 0.0f) {
        if (outCost != 0) {
            *outCost = heightGap + TARGET_COST_UNREACHABLE;
        }
        if (outPoint != 0) {
            *outPoint = fallPos;
        }
        if (outVel != 0) {
            Vu0::Q(*outVel) = Vu0::MulAddX(Vu0::Q(self->velocity), Vu0::Q(self->gravity), Vu0::Scalar(t));
        }
        return;
    }
    // Otherwise the sideways acceleration that closes the gap to the edge of the reach over t
    // (gap = a t^2 / 2), and a cost by the speed it gives.
    toTarget.z = 0.0f;
    f32 sideDistance = NormalizeVector(toTarget, g_zeroVector);
    f32 gap = sideDistance - Fpu::Sqrt(g_targetReach * g_targetReach - heightGap * heightGap);
    Vu0::Set(sideAccel, Vu0::MulX(Vu0::Q(toTarget), Vu0::Scalar((gap + gap) / (t * t))));
    Vu0::Set(vel, Vu0::MulAddX2(Vu0::Q(self->velocity), Vu0::Q(self->gravity), Vu0::Scalar(t), Vu0::Q(sideAccel), Vu0::Scalar(t)));
    if (outCost != 0) {
        *outCost = ((g_leapGapCostWeight + g_leapGapCostWeight) * gap / t) <? TARGET_COST_CAP;
    }
    if (outPoint != 0) {
        Vu0::Q(*outPoint) = Vu0::MulAddX(Vu0::Q(fallPos), Vu0::Q(sideAccel), Vu0::Scalar(t * (t * 0.5f)));
    }
    if (outVel != 0) {
        Vu0::Q(*outVel) = Vu0::MulAddX2(Vu0::Q(self->velocity), Vu0::Q(self->gravity), Vu0::Scalar(t), Vu0::Q(sideAccel), Vu0::Scalar(t));
    }
}

// The score of a leap to the path's point at parameter t (ScorePlayerLeapToPoint).
f32 ScoreTargetPathAt(PathScoreArgs* args, f32 t)
{
    f32 score;
    ScorePlayerLeapToPoint(args->self, args->frame, t, &args->point, &score, 0, 0);
    return score;
}

// The best (lowest) score for a target vector at length t: takes the vector's point there and
// searches for a local minimum of ScoreTargetPathAt (the leap's time) from it, in the vector's
// frame, and gives back the score found.
f32 ScoreTargetPathNearest(PathScoreContext* self, f32 t)
{
    PathScoreFrame frame;
    TargetVector* vector = self->target;
    PathCurve* curve = vector->curve;
    if (curve->vt->sampleAtLength != 0) {
        curve->vt->sampleAtLength(curve, t, &frame.point, 0);
    }
    f32 timeStep = LEAP_TIME_STEP;
    frame.args.self = self->self;
    frame.args.frame = vector->parent;
    frame.args.point = frame.point;

    FindLocalMinimum((MinimumFn)ScoreTargetPathAt, &frame.args, LEAP_TIME_GUESS, timeStep, timeStep, LEAP_TIME_MAX, 0, &frame.score);
    return frame.score;
}

// Tests whether a leap arc is blocked: walks the Hermite arc in 0.1 s steps over the colliders in
// its box and stops at the first span hit more than 100 units from the arc's start (a hit within 50
// of the point after the arc also counts). Gives 1 when the walk stopped before the end of the arc
// (blocked), 0 when it is clear.
s32 AddTargetObstructionCost(f32 duration, BaseObject* self, void* filter, void* filterContext, void* start, void* startVel, Vec4* end, void* endVel, Vec4* afterPoint)
{
    Vec4 lo;
    Vec4 hi;
    Vec4 prevPoint;
    Vec4 arcPoint;
    TargetSpanHit hit;
    s32 count;
    Collider** list;
    // The colliders in the box around the arc (and the point after it).
    PushBackMemoryMark();
    if (afterPoint != 0) {
        Vu0::Q(lo) = Vu0::Min(Vu0::Q(*(Vec4*)start), Vu0::Min(Vu0::Q(*end), Vu0::Q(*afterPoint)));
        Vu0::Q(hi) = Vu0::Max(Vu0::Q(*(Vec4*)start), Vu0::Max(Vu0::Q(*end), Vu0::Q(*afterPoint)));
    } else {
        lo = *(Vec4*)start;
        hi = *end;
    }
    GatherCollidersInBox(self->world, (Collider*)self, &lo, &hi, (s32 (*)(void*, Collider*))filter, filterContext, &count, &list);
    // Walk the arc in OBSTRUCTION_TIME_STEP steps; a hit farther than OBSTRUCTION_END_SLACK from its end stops
    // the walk.
    f32 t = 0.0f;
    for (;;) {
        EvaluateHermiteVectorSegment(duration, t, 1.0f, (const Vec4*)start, (const Vec4*)startVel, end, (const Vec4*)endVel, &arcPoint, 0, 0);
        if (t != 0.0f) {
            if (FindNearestSpanObject(0, &prevPoint, &arcPoint, count, list, (ColliderSpan*)&hit) != 0) {
                if (OBSTRUCTION_END_SLACK < Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(hit.point), Vu0::Q(*end))))) {
                    break;
                }
            }
        }
        prevPoint = arcPoint;
        if (t == duration) {
            break;
        }
        t = duration <? (t + OBSTRUCTION_TIME_STEP);
    }
    // The line on to the point after the arc must be clear too.
    if (afterPoint != 0) {
        if (FindNearestSpanObject(0, &prevPoint, afterPoint, count, list, (ColliderSpan*)&hit) != 0) {
            if (hit.exitTime != 1.0f) {
                if (OBSTRUCTION_AFTER_SLACK < Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(hit.point), Vu0::Q(*afterPoint))))) {
                    // Mark the arc blocked.
                    t = duration - 1.0f;
                }
            }
        }
    }
    PopBackMemoryMark();
    return t < duration;
}

// cost + bias, plus the repeat penalty g_repeatTargetPenalty when target is the one the player has just used.
f32 AddRepeatTargetPenalty(Player* self, void* target, f32 cost, f32 bias)
{
    f32 total = cost + bias;
    if (target == self->penalizedTarget) {
        total = total + g_repeatTargetPenalty;
    }
    return total;
}

// The squared distance between two points, and the distance.
static inline f32 DistanceSquared(const Vec4& a, const Vec4& b)
{
    Vu0::Vec d = Vu0::Sub(Vu0::Vec::Of(a), Vu0::Vec::Of(b));
    return Vu0::ToFloatMoved(Vu0::Dot(d, d));
}

// The attachment that holds where and when the player's current leap lands.
static inline OwnerSnapshotAttachment* LandingPose(Player* self)
{
    return (OwnerSnapshotAttachment*)self->selfPoseSource;
}

static inline f32 Distance(const Vec4& a, const Vec4& b)
{
    return Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(a), Vu0::Q(b))));
}

// Chooses the player's next target by cost: scores candidates of six kinds (objects, paths, aim
// objects, target vectors, points, curves) with a local-minimum search, drops those over the cost
// limit or blocked, and keeps the cheapest (or keep). It sets the target fields, fills the aim
// record and gives the sub-state to enter (one of PLAYER_SUBSTATE_LEAP_TO_*), or the current one
// with a sound if none.
s32 ChoosePlayerTargetByCost(Player* self, BaseObject* keep)
{
    Vec4 landPoint;
    Vec4 bestLandPoint;
    Vec4 landVel;
    Vec4 bestLandVel;
    Vec4 launchVel;
    Vec4 targetPos;
    f32 leapTime;
    f32 cost;
    f32 railStartT;
    f32 railBestT;
    f32 climbStartLength;
    f32 climbBestLength;
    f32 pointBestPlace;
    f32 curveStartLength;
    f32 curveBestLength;
    s32 kind = PLAYER_TARGET_KIND_NONE;
    ListedPointObject* bestSpire;
    Rail* bestRail;
    TargetPoint* bestPoint;
    TargetCurve* bestCurve;
    HookSpot* bestHook;
    TargetVector* bestClimb;
    f32 bestCost;
    f32 bestLeapTime;
    f32 bestRailT;
    f32 bestPointPlace;
    f32 bestCurveLength;
    f32 bestClimbLength;

    // With a target to keep, every other candidate is skipped and the kept one wins whatever it
    // costs.
    if (keep != 0) {
        bestCost = -3.40282347e+38f;
    } else {
        bestCost = 3.40282347e+38f;
    }
    bestLeapTime = 0.0f;
    // Spires: the leap's cost to each one not too far below; each kind of target below is scored
    // the same way, given its own bias, and dropped over the cost limit or when the arc is blocked.
    ComputeUpwardBoostVelocity(self, &launchVel);
    for (ListedPointObject* candidate = (ListedPointObject*)self->world->listedPoints.head; candidate != 0; candidate = *(ListedPointObject**)&candidate->link) {
        ConvertPositionToWorld(candidate, &targetPos);
        if (candidate != keep && candidate->maxHeightAbove < self->pos.z - targetPos.z) {
            continue;
        }
        ScorePlayerTargetPlacement(self, &launchVel, candidate->parent, &targetPos, 0, &leapTime, &cost, &landPoint, &landVel);
        landVel.z = launchVel.z + leapTime * self->gravity.z;
        if (candidate != keep) {
            if (cost >= g_targetMaxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, candidate, cost, g_placementTargetBias);
            if (bestCost <= cost) {
                continue;
            }
            if (AddTargetObstructionCost(leapTime, self, 0, 0, (void*)self->probeVertex, &launchVel, &landPoint, &landVel, 0)) {
                continue;
            }
        }
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestSpire = candidate;
        kind = PLAYER_TARGET_KIND_SPIRE;
        bestCost = bestCost <? cost;
        bestLeapTime = leapTime;
    }
    // Rails: the cheapest place along each rail, searched from the point nearest the player and
    // kept clear of the ends.
    for (Rail* rail = (Rail*)self->world->rails.head; rail != 0; rail = *(Rail**)&rail->link) {
        Vec4 nearestPos;
        CostContext ctx;
        Vec4 railOffset;
        TransformPointBetweenFrames(0, (PlacedObject*)rail->parent, (Vec4*)self->probeVertex, &targetPos);
        if (rail->curve->vt->findNearestPoint) {
            rail->curve->vt->findNearestPoint(rail->curve, &targetPos, 0, &nearestPos, 0, &railStartT, 0);
        }
        TransformPointBetweenFrames((PlacedObject*)rail->parent, 0, &nearestPos, &nearestPos);
        if (rail != keep && rail->maxHeightAbove < self->pos.z - nearestPos.z) {
            continue;
        }
        ctx.self = self;
        ctx.target = rail;
        ctx.v = launchVel;
        // The search's start, step and low end as locals, as retail evaluates them before the high
        // end (passing railStartT directly changes the code).
        f32 start = railStartT;
        f32 step = GetPathCurveSearchStep(rail->curve);
        f32 lo = rail->curve->vt->timeAtLength(rail->curve, g_targetPathEdgeInset);
        FindLocalMinimum((MinimumFn)ScoreRailAt, &ctx, start, step, lo,
                         rail->curve->vt->timeAtLength(rail->curve, rail->curve->vt->endLength(rail->curve) - g_targetPathEdgeInset),
                         &railBestT, &cost);
        if (rail != keep) {
            if (cost >= g_targetMaxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, rail, cost, g_railTargetBias);
            if (bestCost <= cost) {
                continue;
            }
        }
        PlaceOnRail(self, rail, &nearestPos, &railOffset, railBestT);
        ScorePlayerTargetPlacement(self, &launchVel, rail->parent, &nearestPos, &railOffset, &leapTime, 0, &landPoint, &landVel);
        landVel.z = launchVel.z + leapTime * self->gravity.z;
        if (rail != keep && AddTargetObstructionCost(leapTime, self, 0, 0, (void*)self->probeVertex, &launchVel, &landPoint, &landVel, 0)) {
            continue;
        }
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestRail = rail;
        kind = PLAYER_TARGET_KIND_RAIL;
        bestCost = bestCost <? cost;
        bestLeapTime = leapTime;
        bestRailT = railBestT;
    }
    // Hooks: the aim spots that answer to the hook (class 0x76), within reach and not the one just
    // left; the leap's time is searched.
    for (AimSpot* candidate = (AimSpot*)g_aimSpotList.list.head; candidate != 0; candidate = *(AimSpot**)&candidate->link) {
        if (candidate != keep) {
            if (keep != 0) {
                continue;
            }
            if (candidate == self->previousBoundObject) {
                continue;
            }
            if ((candidate->attackMask & ATTACK_KIND_HOOK) == 0) {
                continue;
            }
            if (!IsObjectOfKind(candidate, OBJECT_CLASS_HOOK)) {
                continue;
            }
        }
        GetObjectWorldPosition(candidate, &targetPos);
        if (candidate != keep) {
            if (((HookSpot*)candidate)->maxHeightAbove < self->pos.z - targetPos.z) {
                continue;
            }
            // The test kept in a flag: a plain if on it changes the code.
            s32 far = g_farTargetDistance * g_farTargetDistance < DistanceSquared(targetPos, self->worldPos);
            if (far) {
                continue;
            }
        }
        PathScoreArgs args;
        Vec4 targetWorldPos;
        args.self = self;
        args.frame = candidate->parent;
        args.point = candidate->pos;
        FindLocalMinimum((MinimumFn)ScoreTargetPathAt, &args, LEAP_TIME_GUESS, LEAP_TIME_STEP, LEAP_TIME_MIN, LEAP_TIME_MAX, &leapTime, &cost);
        ScorePlayerLeapToPoint(self, args.frame, leapTime, &args.point, 0, &landPoint, &landVel);
        if (candidate != keep) {
            if (cost >= g_targetMaxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, candidate, cost, g_hookTargetBias);
            if (bestCost <= cost) {
                continue;
            }
            TransformPointBetweenFrames((PlacedObject*)args.frame, 0, &args.point, &targetWorldPos);
            if (AddTargetObstructionCost(leapTime, self, 0, 0, &self->worldPos, &self->velocity, &landPoint, &landVel, &targetWorldPos)) {
                continue;
            }
        }
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestLandPoint.z -= LANDING_POSE_RISE;
        bestHook = (HookSpot*)candidate;
        kind = PLAYER_TARGET_KIND_HOOK;
        bestCost = cost <? bestCost;
        bestLeapTime = leapTime;
    }
    // Climbing paths: the cheapest place along each one, then the leap's time to it.
    for (TargetVector* candidate = (TargetVector*)g_targetVectors.list.head; candidate != 0; candidate = *(TargetVector**)&candidate->link) {
        Vec4 nearestPos;
        PathScoreContext nearSearch;
        PathScoreArgs args;
        Vec4 targetWorldPos;
        TransformPointBetweenFrames(0, (PlacedObject*)candidate->parent, &self->worldPos, &targetPos);
        if (candidate->curve->vt->findNearestPoint) {
            candidate->curve->vt->findNearestPoint(candidate->curve, &targetPos, 0, &nearestPos, 0, 0, &climbStartLength);
        }
        TransformPointBetweenFrames((PlacedObject*)candidate->parent, 0, &nearestPos, &nearestPos);
        if (candidate != keep) {
            if (candidate->maxHeightAbove < self->pos.z - nearestPos.z) {
                continue;
            }
            // The test kept in a flag: a plain if on it changes the code.
            s32 far = g_farTargetDistance < Distance(nearestPos, self->worldPos);
            if (far) {
                continue;
            }
        }
        nearSearch.self = self;
        nearSearch.target = candidate;
        FindLocalMinimum((MinimumFn)ScoreTargetPathNearest, &nearSearch, climbStartLength, CLIMB_SEARCH_STEP, CLIMB_EDGE_INSET, candidate->curve->vt->endLength(candidate->curve) - CLIMB_EDGE_INSET,
                         &climbBestLength, &cost);
        if (candidate != keep) {
            if (cost >= g_targetMaxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, candidate, cost, g_nearestPathTargetBias);
            if (bestCost <= cost) {
                continue;
            }
        }
        args.self = self;
        args.frame = candidate->parent;
        if (candidate->curve->vt->sampleAtLength) {
            candidate->curve->vt->sampleAtLength(candidate->curve, climbBestLength, &args.point, 0);
        }
        FindLocalMinimum((MinimumFn)ScoreTargetPathAt, &args, LEAP_TIME_GUESS, LEAP_TIME_STEP, LEAP_TIME_MIN, LEAP_TIME_MAX, &leapTime, 0);
        ScorePlayerLeapToPoint(self, args.frame, leapTime, &args.point, 0, &landPoint, &landVel);
        if (candidate != keep) {
            TransformPointBetweenFrames((PlacedObject*)candidate->parent, 0, &args.point, &targetWorldPos);
            if (AddTargetObstructionCost(leapTime, self, 0, 0, &self->worldPos, &self->velocity, &landPoint, &landVel, &targetWorldPos)) {
                continue;
            }
        }
        bestLandPoint = landPoint;
        kind = PLAYER_TARGET_KIND_CLIMB;
        bestLandPoint.z -= LANDING_POSE_RISE;
        bestLandVel = landVel;
        bestClimb = candidate;
        bestCost = cost <? bestCost;
        bestLeapTime = leapTime;
        bestClimbLength = climbBestLength;
    }
    // Target points: the cheapest place round each point's circle, from the player's bearing.
    for (TargetPoint* candidate = (TargetPoint*)g_targetPointList.head; candidate != 0; candidate = *(TargetPoint**)&candidate->link) {
        CostContext ctx;
        Vec4 fromPoint;
        // The point and curve searches weigh their cost and test it against the limit, both
        // named here (bound by reference: their %hi parts are formed at the top of the body).
        const f32& weight = g_targetCostWeight;
        const f32& maxCost = g_targetMaxCost;
        ConvertPositionToWorld(candidate, &targetPos);
        if (candidate->maxHeightAbove < self->pos.z - targetPos.z) {
            continue;
        }
        // The scorer named before the bearing is worked out (passed inline, the code changes).
        MinimumFn scorer = (MinimumFn)ScoreTargetPointAt;
        Vu0::Set(fromPoint, Vu0::Sub(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(targetPos)).q);
        ctx.v = self->velocity;
        ctx.self = self;
        ctx.target = candidate;
        FindLocalMinimum(scorer, &ctx, ArctangentOfRatio(fromPoint.y, fromPoint.x) * candidate->circleRadius, g_pointSearchStep, -3.40282347e+38f, 3.40282347e+38f, &pointBestPlace, &cost);
        cost = cost * weight;
        if (candidate != keep) {
            if (cost >= maxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, candidate, cost, g_pointTargetBias);
            if (bestCost <= cost) {
                continue;
            }
        }
        PlaceOnTargetPoint(candidate, &targetPos, 0, pointBestPlace);
        ScorePlayerTargetPlacement(self, &self->velocity, candidate->parent, &targetPos, 0, &leapTime, 0, &landPoint, &landVel);
        landVel.z = self->velocity.z + leapTime * self->gravity.z;
        if (candidate != keep && AddTargetObstructionCost(leapTime, self, 0, 0, (void*)self->probeVertex, &self->velocity, &landPoint, &landVel, 0)) {
            continue;
        }
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestPoint = candidate;
        kind = PLAYER_TARGET_KIND_POINT;
        bestCost = cost <? bestCost;
        bestLeapTime = leapTime;
        bestPointPlace = pointBestPlace;
    }
    // Target curves: the cheapest place along each curve, clear of its ends.
    for (TargetCurve* candidate = (TargetCurve*)g_targetCurveList.head; candidate != 0; candidate = *(TargetCurve**)&candidate->link) {
        Vec4 nearestPos;
        CostContext ctx;
        const f32& weight = g_targetCostWeight;
        const f32& maxCost = g_targetMaxCost;
        TransformPointBetweenFrames(0, (PlacedObject*)candidate->parent, (Vec4*)self->probeVertex, &targetPos);
        if (candidate->curve->vt->findNearestPoint) {
            candidate->curve->vt->findNearestPoint(candidate->curve, &targetPos, 0, &nearestPos, 0, 0, &curveStartLength);
        }
        TransformPointBetweenFrames((PlacedObject*)candidate->parent, 0, &nearestPos, &nearestPos);
        if (candidate->maxHeightAbove < self->pos.z - nearestPos.z) {
            continue;
        }
        ctx.self = self;
        ctx.v = self->velocity;
        ctx.target = candidate;
        FindLocalMinimum((MinimumFn)ScoreTargetCurveAt, &ctx, curveStartLength, g_curveSearchStep, CURVE_EDGE_INSET, candidate->curve->vt->endLength(candidate->curve) - CURVE_EDGE_INSET,
                         &curveBestLength, &cost);
        cost = cost * weight;
        if (candidate != keep) {
            if (cost >= maxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, candidate, cost, g_curveTargetBias);
            if (bestCost <= cost) {
                continue;
            }
        }
        PlaceOnTargetCurve(candidate, &nearestPos, 0, curveBestLength);
        ScorePlayerTargetPlacement(self, &self->velocity, candidate->parent, &nearestPos, 0, &leapTime, 0, &landPoint, &landVel);
        landVel.z = self->velocity.z + leapTime * self->gravity.z;
        if (candidate != keep && AddTargetObstructionCost(leapTime, self, 0, 0, (void*)self->probeVertex, &self->velocity, &landPoint, &landVel, 0)) {
            continue;
        }
        bestCost = cost <? bestCost;
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestCurve = candidate;
        kind = PLAYER_TARGET_KIND_CURVE;
        bestLeapTime = leapTime;
        bestCurveLength = curveBestLength;
    }
    // After a failed code checksum, the leap fails at random once the game has run 30 to 120 s.
    if (g_codeChecksumFailed != 0 && g_gameClock.time > RandomFloatInRange(30.0f, 120.0f)) {
        return self->subState;
    }
    s32 substate;
    // Take the winner as the player's target, or play the failure sound and stay.
    switch (kind) {
    case PLAYER_TARGET_KIND_SPIRE:
        self->targetNode = bestSpire;
        substate = PLAYER_SUBSTATE_LEAP_TO_SPIRE;
        break;
    case PLAYER_TARGET_KIND_RAIL:
        self->targetTrack = bestRail;
        self->trackPos = bestRailT;
        self->trackDistance = bestRail->curve->vt->lengthAtTime(bestRail->curve, bestRailT);
        substate = PLAYER_SUBSTATE_LEAP_TO_RAIL;
        break;
    case PLAYER_TARGET_KIND_POINT:
        self->targetPoint = bestPoint;
        self->targetPointPlace = bestPointPlace;
        substate = PLAYER_SUBSTATE_LEAP_TO_POINT;
        break;
    case PLAYER_TARGET_KIND_CURVE:
        self->targetCurve = bestCurve;
        self->targetCurvePos = bestCurveLength;
        substate = PLAYER_SUBSTATE_LEAP_TO_CURVE;
        break;
    case PLAYER_TARGET_KIND_HOOK:
        self->aimCurve = 0;
        self->boundObject = bestHook;
        self->aimTarget = bestHook;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        substate = PLAYER_SUBSTATE_LEAP_TO_HOOK;
        break;
    case PLAYER_TARGET_KIND_CLIMB:
        self->aimCurve = bestClimb;
        self->aimCurvePos = bestClimbLength;
        self->boundObject = 0;
        self->aimTarget = 0;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        substate = PLAYER_SUBSTATE_LEAP_TO_CLIMB;
        break;
    default:
        StartSoundEffect(SOUND_TARGET_NOT_FOUND, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
        substate = self->subState;
        break;
    }
    // Where and when the leap lands, for the player's pose.
    LandingPose(self)->time = g_gameClock.time + bestLeapTime;
    LandingPose(self)->pos = bestLandPoint;
    LandingPose(self)->pos.z += LANDING_POSE_RISE;
    LandingPose(self)->vec = bestLandVel;
    return substate;
}

// v made unit length, or fallback when shorter than 0.0001 (as player_path.cpp's).
static inline Vu0::Vec NormalizeOrElse(Vu0::Vec v, Vu0::Vec fallback)
{
    u128 len = Vu0::Length(v.q);
    Vu0::Vec r;
    if (Vu0::ToFloatMoved(len) < 0.0001f) {
        r = fallback;
    } else {
        r.q = Vu0::DivX(v.q, len);
    }
    return r;
}

// The player's control in state 6, by its context mode: sneaking (either way) eases the player
// onto its target curve, point or held object and moves it sideways with the stick; in a barrel,
// or invisible with the moving reward, it walks by the stick; on a spire it only turns; on a rail
// it walks along the rail (or slides); reaching aims at the target. Every case ends in
// SetPlayerState. The vectors are the function's own and shared between the cases, as retail's
// frame shows (0x00 to 0x90, then the four floats); scaleSlot is the stack slot of the scale
// vectors, stored after their products.
void ControlPlayerOnTarget(Player* self, PadRecord* pad)
{
    // Each vector's use when sneaking, then on a rail (named by reference or in their own
    // blocks, the rail's uses change the code: references add stores, own blocks grow the frame).
    Vec4 place;         // the place on the target / the probe in the rail's frame
    Vec4 ramp;          // the approach RampProfile / the rail's nearest point, in its frame
    Vec4 approach;      // the eased step onto the place / the rail's direction, in its frame
    Vec4 sideDir;       // the sideways direction / the rail's point in the world
    Vec4 stickDir;      // the stick's direction / the rail's direction in the world
    Vec4 sideStep;      // the sideways step / the way to walk
    Vec4 scaleSlot;
    Vec4 railStickDir;
    Vec4 guideProbe;    // the probe in the steering guide's frame, then the edge RampProfile
    Vec4 guideDir;
    f32 heading;
    f32 lo;
    f32 hi;
    f32 end;
    s32 state = self->state;
    s32 substate = self->subState;
    switch (self->contextMode) {
    case PLAYER_CONTEXT_MODE_SNEAK:
    case PLAYER_CONTEXT_MODE_SNEAK_REVERSED: {
        // The place on the target nearest the player and the heading that faces it, then ease onto
        // that place at the sneak clip's speed.
        if (self->targetCurve != 0) {
            FindTargetCurveLengthNearCollider(self->targetCurve, &self->targetCurvePos, &place, &heading);
        } else if (self->targetPoint != 0) {
            PlaceTargetPointNearCollider(self->targetPoint, &place, &heading);
        } else {
            FindRingPointTowardCollider(self->heldObject, &place, &heading);
        }
        f32 speed;
        if (self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
            speed = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->sneakSlots[4].velocity))) *
                    ((PhasePlayer*)self->stateAnimPlayer)->speed;
        } else {
            speed = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->sneakReversedSlots[2].velocity))) *
                    ((PhasePlayer*)self->stateAnimPlayer)->speed;
        }
        place.z = self->pos.z;
        ramp.x = speed;
        ramp.y = 0.0f;
        ramp.z = g_sneakApproachRampTime;
        ApproachPointWithRamp(Vu0::Q(self->pos), Vu0::Q(place), g_gameClock.dt, (RampProfile*)&ramp, &approach);
        // Move sideways with the stick's part along the target (none below SNEAK_STICK_DEAD_ZONE),
        // within the speed the easing leaves, and short of an open curve's ends.
        f32 sideHeading;
        if (self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
            sideHeading = heading + 1.57079637f;
        } else {
            sideHeading = heading - 1.57079637f;
        }
        ComputePolarOffset((Vec3*)&sideDir, sideHeading, 1.0f, 0.0f);
        ComputePolarOffset((Vec3*)&stickDir, self->stickHeading, 1.0f, 0.0f);
        f32 cosine = g_sneakStickGain * Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(sideDir), Vu0::Q(stickDir)));
        f32 side;
        side = ClampBetween(cosine, -1.0f, 1.0f);
        side = side * self->stickLevel;
        if (__builtin_fabsf(side) < SNEAK_STICK_DEAD_ZONE) {
            side = 0.0f;
        }
        f32 sideSpeed = side * speed;
        sideSpeed = Fpu::Sqrt(speed * speed - Vu0::ToFloat(Vu0::Dot(Vu0::Q(approach), Vu0::Q(approach)))) <? sideSpeed;
        f32 limitedSpeed;
        if (self->targetCurve != 0 && self->targetCurve->curve->wrap == 0) {
            ApproachValueWithRamp(self->targetCurvePos, CURVE_EDGE_INSET, g_gameClock.dt, (RampProfile*)&ramp, &lo);
            PathCurve* shape = self->targetCurve->curve;
            ApproachValueWithRamp(self->targetCurvePos, shape->lengths[shape->count - 1] - CURVE_EDGE_INSET, g_gameClock.dt, (RampProfile*)&ramp, &hi);
            limitedSpeed = ClampBetween(sideSpeed, lo, hi);
        } else {
            limitedSpeed = sideSpeed;
        }
        // The drive in the player's frame. Moving picks the sneak sub-state and, sneaking forward,
        // the camera phase by the way it moves; still, a push at an open end picks an end sub-state
        // (CONTEXT_SNEAK_18 or 19 by the end and the sneak's way).
        Vu0::Vec sideScale = Vu0::Vec::FromFloat(limitedSpeed);
        Vu0::Q(sideStep) = Vu0::MulX(Vu0::Q(sideDir), sideScale.q);
        u128 vel = Vu0::Q(approach);
        u128 localVel = Vu0::RotateTransposed(self->headingMatrix, Vu0::Add(vel, Vu0::Q(sideStep)));
        *(Vu0::Vec*)&scaleSlot = sideScale;
        Vu0::Vec flip = Vu0::Vec::FromFloat(-1.0f);
        u128 drive = Vu0::MulX(localVel, flip.q);
        *(Vu0::Vec*)&scaleSlot = flip;
        *(Vu0::Vec*)&self->headingVelocity = *(Vu0::Vec*)&drive;
        if (g_driveSpeedThreshold < Vu0::ToFloat(Vu0::Length(drive))) {
            substate = PLAYER_SUBSTATE_CONTEXT_SNEAK;
            if (self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
                if (SNEAK_FAST_SPEED < Vu0::ToFloat(Vu0::Length(vel))) {
                    SetPlayerOnOffPhase(self, SNEAK_PHASE_FAST);
                } else if (SNEAK_DRIFT_SPEED < self->headingVelocity.y) {
                    SetPlayerOnOffPhase(self, SNEAK_PHASE_FORWARD);
                } else if (self->headingVelocity.y < -SNEAK_DRIFT_SPEED) {
                    SetPlayerOnOffPhase(self, SNEAK_PHASE_BACKWARD);
                }
            }
        } else {
            substate = PLAYER_SUBSTATE_CONTEXT_IDLE;
            if (sideSpeed < -g_driveSpeedThreshold && (self->targetCurve->openEnds & TARGET_CURVE_OPEN_START)) {
                substate = self->contextMode == PLAYER_CONTEXT_MODE_SNEAK ? PLAYER_SUBSTATE_CONTEXT_SNEAK_19 : PLAYER_SUBSTATE_CONTEXT_SNEAK_18;
            } else if (g_driveSpeedThreshold < sideSpeed && (self->targetCurve->openEnds & TARGET_CURVE_OPEN_END)) {
                substate = self->contextMode == PLAYER_CONTEXT_MODE_SNEAK ? PLAYER_SUBSTATE_CONTEXT_SNEAK_18 : PLAYER_SUBSTATE_CONTEXT_SNEAK_19;
            }
            if (self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
                SetPlayerOnOffPhase(self, SNEAK_PHASE_STILL);
            }
        }
        self->heading = heading;
        // Entering goes on until the player faces the heading.
        if (self->subState == PLAYER_SUBSTATE_CONTEXT_ENTER) {
            f32 off = __builtin_fabsf(WrapAngle(ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x) - self->heading));
            if (g_contextEnterTurnLimit < off) {
                substate = PLAYER_SUBSTATE_CONTEXT_ENTER;
            }
        }
        break;
    }
    case PLAYER_CONTEXT_MODE_BARREL:
        if (self->subState == PLAYER_SUBSTATE_CONTEXT_IDLE || self->subState == PLAYER_SUBSTATE_CONTEXT_MOVE) {
            if (0.0f < self->stickLevel) {
                substate = PLAYER_SUBSTATE_CONTEXT_MOVE;
                SetPlayerBlendWeights(self->stickHeading, self->stickLevel, self, self->barrelItems, self->barrelBlend);
            } else {
                Vu0::Q(self->headingVelocity) = Vu0::Zero();
                substate = PLAYER_SUBSTATE_CONTEXT_IDLE;
            }
        }
        break;
    case PLAYER_CONTEXT_MODE_INVISIBLE:
        if (GetUsableVaultRewards() & VAULT_REWARD_INVISIBLE_MOVE) {
            if (0.0f < self->stickLevel) {
                substate = PLAYER_SUBSTATE_CONTEXT_MOVE;
                SetPlayerBlendWeights(self->stickHeading, self->stickLevel * g_invisibleMoveStickScale, self, self->sixWayItems, self->sixWayBlend);
            } else {
                Vu0::Q(self->headingVelocity) = Vu0::Zero();
                substate = PLAYER_SUBSTATE_CONTEXT_IDLE;
            }
        } else {
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            substate = PLAYER_SUBSTATE_CONTEXT_IDLE;
        }
        break;
    case PLAYER_CONTEXT_MODE_SPIRE:
        self->heading = self->stickHeading;
        Vu0::Q(self->headingVelocity) = Vu0::Zero();
        break;
    case PLAYER_CONTEXT_MODE_RAIL: {
        // The rail's point and direction nearest the player; a sliding rail drops the player off
        // its ends.
        Rail* rail = self->targetTrack;
        BaseObject* frame = rail->parent;
        PathCurve* shape = rail->curve;
        TransformPointBetweenFrames(0, (PlacedObject*)frame, (Vec4*)self->probeVertex, &place);
        if (shape->vt->findNearestNearTime != 0) {
            shape->vt->findNearestNearTime(shape, self->trackPos, &place, 0, &ramp, &approach, &self->trackPos, &self->trackDistance);
        }
        TransformPointBetweenFrames((PlacedObject*)frame, 0, &ramp, &sideDir);
        TransformDirectionBetweenFrames((PlacedObject*)frame, 0, &approach, &stickDir);
        if (rail->slides != 0 && shape->wrap == 0) {
            if (self->trackPos <= 0.0f || shape->times[shape->count - 1] <= self->trackPos) {
                state = PLAYER_STATE_AIR;
                substate = PLAYER_SUBSTATE_FALL;
                break;
            }
        }
        // The way to walk: the stick along the rail's direction (or its steering guide's), picked
        // and kept as on a path.
        stickDir.z = 0.0f;
        *(Vu0::Vec*)&stickDir = NormalizeOrElse(Vu0::Vec::Of(stickDir), Vu0::Vec::Of(g_unitXVector));
        f32 angle = ArctangentOfRatio(stickDir.y, stickDir.x);
        ComputePolarOffset((Vec3*)&railStickDir, self->stickHeading, 1.0f, 0.0f);
        if (rail->steerGuide == 0) {
            sideStep = stickDir;
        } else {
            BaseObject* guideFrame = rail->steerGuide->parent;
            TransformPointBetweenFrames(0, (PlacedObject*)guideFrame, (Vec4*)self->probeVertex, &guideProbe);
            PathCurve* guideShape = rail->steerGuide->curve;
            if (guideShape->vt->findNearestPoint != 0) {
                guideShape->vt->findNearestPoint(guideShape, &guideProbe, 0, 0, &guideDir, 0, 0);
            }
            TransformDirectionBetweenFrames((PlacedObject*)guideFrame, 0, &guideDir, &sideStep);
        }
        sideStep.z = 0.0f;
        *(Vu0::Vec*)&sideStep = NormalizeOrElse(Vu0::Vec::Of(sideStep), Vu0::Vec::Of(g_unitXVector));
        f32 along = Vu0::ToFloat(Vu0::Dot(Vu0::Q(railStickDir), Vu0::Q(sideStep)));
        // A way once picked holds until the stick lets go; a fresh push picks the way it leans.
        switch (self->pathStickSide) {
        case PATH_STICK_FORWARD:
            if (self->stickLevel < PATH_STICK_RELEASE) {
                self->pathStickSide = PATH_STICK_NONE;
            } else if (along < -PATH_STICK_TURN_COSINE) {
                self->pathStickSide = PATH_STICK_BACKWARD;
            }
            break;
        case PATH_STICK_BACKWARD:
            if (self->stickLevel < PATH_STICK_RELEASE) {
                self->pathStickSide = PATH_STICK_NONE;
            } else if (PATH_STICK_TURN_COSINE < along) {
                self->pathStickSide = PATH_STICK_FORWARD;
            }
            break;
        case PATH_STICK_NONE:
            if (PATH_STICK_PRESS < pad->stickMagnitude) {
                if (0.0f <= along) {
                    self->pathStickSide = PATH_STICK_FORWARD;
                } else {
                    self->pathStickSide = PATH_STICK_BACKWARD;
                }
            }
            break;
        }
        switch (self->pathStickSide) {
        case PATH_STICK_FORWARD:
            self->trackReversed = 0;
            break;
        case PATH_STICK_BACKWARD:
            self->trackReversed = 1;
            break;
        }
        // How far to walk: the stick, short of the rail's ends; a sliding rail walks not at all.
        if (rail->slides != 0) {
            along = 0.0f;
        } else {
            // The ramp as a RampProfile (maxSpeed in x, endSpeed in y, rampTime in z).
            guideProbe.y = -self->railItems[0].velocity.x;
            guideProbe.x = -self->railItems[1].velocity.x;
            guideProbe.z = g_railEdgeRampTime;
            if (shape->wrap != 0) {
                end = guideProbe.x;
            } else if (self->trackReversed != 0) {
                ApproachValueWithRamp(self->trackDistance, g_targetPathEdgeInset, g_frameDt, (RampProfile*)&guideProbe, &end);
                end = -end;
            } else {
                ApproachValueWithRamp(self->trackDistance, shape->vt->endLength(shape) - g_targetPathEdgeInset, g_frameDt, (RampProfile*)&guideProbe, &end);
            }
            // The stick level that gives that speed between the end and full speeds.
            f32 levelLimit = (end - guideProbe.y) / (guideProbe.x - guideProbe.y);
            along = ClampBetween(self->stickLevel, 0.0f, levelLimit);
        }
        if (self->trackReversed != 0) {
            angle = WrapAngle(angle + 3.14159274f);
        }
        if (0.0f < along) {
            substate = PLAYER_SUBSTATE_CONTEXT_MOVE;
            SetPlayerBlendWeights(angle, along, self, self->railItems, self->railBlend);
        } else {
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->heading = angle;
            substate = PLAYER_SUBSTATE_CONTEXT_IDLE;
        }
        break;
    }
    case PLAYER_CONTEXT_MODE_REACH:
        AimPlayerAtTarget(self);
        // fall through: reaching stands still
    default:
        Vu0::Q(self->headingVelocity) = Vu0::Zero();
        break;
    }
    SetPlayerState(self, state, substate);
}

// For a foot probe, finds where the foot meets the track the player rides: takes the track point at
// the probe's offset (flipped, wrapped or clamped to the track's limit), looks for a collider span
// between the probe point and it, and stores the span's far end relative to the probe at +0x20 of
// out (zero for an inactive probe).
void CollectPlayerTargetSpans(Player* self, TargetProbe* probe, u8* footPart)
{
    Vec4 pos;
    Vec4 localPoint;
    ColliderSpan span;
    if (probe->active == 0) {
        // the object's class is not known
        *(Vec4*)(footPart + 0x20) = g_zeroVector;
        return;
    }
    // The track point under the foot: the probe's offset along the track, the way the player faces.
    Rail* rail = self->targetTrack;
    PathCurve* shape = rail->curve;
    BaseObject* frame = rail->parent;
    f32 offset = probe->point.x;
    if (self->trackReversed != 0) {
        offset = -offset;
    }
    f32 limit = shape->vt->endLength(shape);
    f32 along;
    if (shape->wrap != 0) {
        along = WrapModulo(self->trackDistance + offset, limit);
    } else {
        along = ClampBetween(self->trackDistance + offset, *shape->lengths, limit);
    }
    if (shape->vt->sampleAtLength != 0) {
        shape->vt->sampleAtLength(shape, along, &pos, 0);
    }
    TransformPointBetweenFrames((PlacedObject*)frame, self, &pos, &localPoint);
    if (CollectBoundsSpans(&probe->end, &probe->point, &localPoint, probe->radius, 1, &span) > 0) {
        // the object's class is not known
        Vu0::Q(*(Vec4*)(footPart + 0x20)) = Vu0::Sub(Vu0::Q(span.q[1]), Vu0::Q(probe->point));
    }
}

// Where the state clip's player is in its clip, as a fraction of the clip (0 to 1), led by
// g_phaseTimeOffset of play.
static inline f32 StateClipPhase(Player* self)
{
    PhasePlayer* clipPlayer = (PhasePlayer*)self->stateAnimPlayer;
    return WrapModulo((clipPlayer->time + g_phaseTimeOffset * clipPlayer->speed) / clipPlayer->clip->length, 1.0f);
}

// The per-frame update of the player's state 6 by sub-state: CONTEXT_SNEAK and CONTEXT_MOVE update
// the animation blend weights for the target mode (eight- or six-entry blend) and play the
// phase-crossing sounds for the animation's phase, with the push limit kept in CONTEXT_SNEAK;
// CONTEXT_IDLE on a track measures both foot probes and collects the spans they touch.
void UpdatePlayerTargetPhase(Player* self)
{
    switch (self->subState) {
    case PLAYER_SUBSTATE_CONTEXT_SNEAK: {
        BlendSlot* slots;
        RuntimeAnimation* blend;
        void* sounds;
        switch (self->contextMode) {
        case PLAYER_CONTEXT_MODE_SNEAK:
            slots = self->sneakSlots;
            blend = self->sneakBlend;
            sounds = &self->phaseSoundStates[3];
            break;
        case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
            slots = self->sneakReversedSlots;
            blend = self->sneakReversedBlend;
            sounds = &self->phaseSoundStates[4];
            break;
        case PLAYER_CONTEXT_MODE_INVISIBLE:
            slots = self->eightWaySlots;
            blend = self->eightWayBlend;
            sounds = &self->phaseSoundStates[1];
            break;
        }
        UpdateEightEntryBlendWeights(self, slots, blend);
        f32 phase = StateClipPhase(self);
        // With the player's own on/off object forced, keep the peak weight of the side clip of the
        // camera phase (BACKWARD or FORWARD).
        if (self->forcedOnOffObject == self->ownOnOffObject) {
            s32 sneakPhase = self->onOffPhase;
            // The phase tested as a range, then 1 against 2, the order retail tests it (a test of
            // each phase in turn, and a range test with the slot picked first, change the code).
            if (sneakPhase < SNEAK_PHASE_STILL) {
                if (sneakPhase > SNEAK_PHASE_FAST) {
                    if (sneakPhase == SNEAK_PHASE_BACKWARD) {
                        self->sneakPeakWeight >?= self->sneakSlots[1].weight;
                    } else {
                        self->sneakPeakWeight >?= self->sneakSlots[0].weight;
                    }
                }
            }
        }
        PlayPhaseCrossingSound(self, (f32*)sounds, phase);
        break;
    }
    case PLAYER_SUBSTATE_CONTEXT_MOVE: {
        switch (self->contextMode) {
        case PLAYER_CONTEXT_MODE_RAIL:
            UpdateSixEntryBlendWeights(self, self->railItems, self->railBlend, self->stateAnimPlayer);
            break;
        case PLAYER_CONTEXT_MODE_BARREL:
            UpdateSixEntryBlendWeights(self, self->barrelItems, self->barrelBlend, self->stateAnimPlayer);
            break;
        case PLAYER_CONTEXT_MODE_INVISIBLE:
            UpdateSixEntryBlendWeights(self, self->sixWayItems, self->sixWayBlend, self->stateAnimPlayer);
            break;
        }
        f32 phase = StateClipPhase(self);
        PlayPhaseCrossingSound(self, (f32*)self->phaseSoundStates, phase);
        break;
    }
    case PLAYER_SUBSTATE_CONTEXT_IDLE:
        if (self->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
            f32 footLift = RAIL_FOOT_LIFT;
            u8* probeA = (u8*)&self->footProbeA;
            MeasurePlayerFootProbe(self, self->footTipA, self->legPartA, self->footPartA, footLift, probeA);
            u8* probeB = (u8*)&self->footProbeB;
            MeasurePlayerFootProbe(self, self->footTipB, self->legPartB, self->footPartB, footLift, probeB);
            CollectPlayerTargetSpans(self, (TargetProbe*)probeA, (u8*)self->footPartA);
            CollectPlayerTargetSpans(self, (TargetProbe*)probeB, (u8*)self->footPartB);
        }
        break;
    }
}

// Keeps the player pinned to what it stands on, by adding object contacts at its probe point: on a
// spire at the spire's position and, on a rail, at the point of the rail nearest the player, with
// the rail's direction; when the player moves off the end of an open rail it puts the contact at
// the end instead (the direction reversed at the far end).
void PinPlayerToTarget(Player* self)
{
    Vec4 pos;
    Vec4 localPoint;
    Vec4 localDir;
    Vec4 world;
    Vec4 dir;
    Vec4 scaleSlot;
    s32 contactAxes;
    switch (self->contextMode) {
    case PLAYER_CONTEXT_MODE_SPIRE:
        ConvertPositionToWorld(self->targetNode, &pos);
        AddPlayerObjectContacts(self, PLAYER_CONTACT_SPIRE, self->targetNode, &pos, 0, (Vec4*)self->probeVertex);
        break;
    case PLAYER_CONTEXT_MODE_RAIL: {
        Rail* rail = self->targetTrack;
        BaseObject* frame = rail->parent;
        PathCurve* shape = rail->curve;
        TransformPointBetweenFrames(0, (PlacedObject*)frame, (Vec4*)self->probeVertex, &pos);
        if (shape->vt->findNearestNearTime != 0) {
            shape->vt->findNearestNearTime(shape, self->trackPos, &pos, 0, &localPoint, &localDir, &self->trackPos, &self->trackDistance);
        }
        TransformPointBetweenFrames((PlacedObject*)frame, 0, &localPoint, &world);
        TransformDirectionBetweenFrames((PlacedObject*)frame, 0, &localDir, &dir);
        contactAxes = PLAYER_CONTACT_RAIL;
        // Moving out past an open, non-sliding rail's end (within g_targetPathEdgeInset of it): the
        // contact holds the player at that point.
        if (self->targetTrack->slides == 0 && shape->wrap == 0) {
            f32 along = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(self->velocity), Vu0::Q(dir)));
            f32 side = -Vu0::ToFloat(Vu0::Dot(Vu0::Rotate(self->rot, Vu0::Q(self->headingVelocity)), Vu0::Q(dir)));
            // The goto joins the two ends' cases at the call as retail does; an else-if chain and a
            // test of contactAxes before the second end (both without the gotos) change the code.
            if (along < -2.0f || side < 2.0f) {
                f32 startLimit = shape->lengths[0] + g_targetPathEdgeInset;
                if (self->trackDistance < startLimit) {
                    if (shape->vt->sampleAtLength != 0) {
                        shape->vt->sampleAtLength(shape, startLimit, &localPoint, 0);
                    }
                    TransformPointBetweenFrames((PlacedObject*)frame, 0, &localPoint, &world);
                    contactAxes = PLAYER_CONTACT_RAIL_END;
                    goto addContacts;
                }
            }
            if (2.0f < along || -2.0f < side) {
                f32 endLimit = shape->lengths[shape->count - 1] - g_targetPathEdgeInset;
                if (endLimit < self->trackDistance) {
                    if (shape->vt->sampleAtLength != 0) {
                        shape->vt->sampleAtLength(shape, endLimit, &localPoint, 0);
                    }
                    TransformPointBetweenFrames((PlacedObject*)frame, 0, &localPoint, &world);
                    // Facing back along the rail at its far end.
                    Vu0::Q(scaleSlot) = Vu0::FromFloat(-1.0f);
                    Vu0::Q(dir) = Vu0::MulX(Vu0::Q(dir), Vu0::Q(scaleSlot));
                    contactAxes = PLAYER_CONTACT_RAIL_END;
                    goto addContacts;
                }
            }
        }
    addContacts:
        AddPlayerObjectContacts(self, contactAxes, self->targetTrack, &world, &dir, (Vec4*)self->probeVertex);
        break;
    }
    }
}

// Changes the player's on/off phase (a SneakPhase, stamping the time): drifting either way sets
// the camera's spring to POSITION_ONLY when the forced on/off object is the player's own and to
// NORMAL otherwise; standing still sets it to SLOW.
void SetPlayerOnOffPhase(Player* self, s32 phase)
{
    if (phase == self->onOffPhase) {
        return;
    }
    self->onOffPhase = phase;
    self->onOffPhaseTime = g_gameClock.time;
    self->sneakPeakWeight = 0.0f;
    if (phase <= SNEAK_PHASE_FAST) {
        return;
    }
    if (phase >= SNEAK_PHASE_STILL) {
        if (phase == SNEAK_PHASE_STILL) {
            self->cameraSpringMode = CAMERA_SPRING_SLOW;
        }
        return;
    }
    if (self->forcedOnOffObject == self->ownOnOffObject) {
        self->cameraSpringMode = CAMERA_SPRING_POSITION_ONLY;
    } else {
        self->cameraSpringMode = CAMERA_SPRING_NORMAL;
    }
}

// Puts the player's own on/off object back to its defaults (orbit flags 5, the defaults block, no
// mesh or curve) and forces its state to 0.
void ResetPlayerOnOffObject(Player* self)
{
    OnOffObject* onOff = self->ownOnOffObject;
    onOff->orbitFlags = 5;
    onOff->meshPointCount = 0;
    onOff->meshLinkCount = 0;
    onOff->curve = 0;
    onOff->cameraBlock = *(OnOffCameraBlock*)&g_onOffObjectDefaults;
    onOff->holdEnabled = 1;
    onOff->controllerKindBase = 3;
    onOff->usesCylindricalFrame = 0;
    onOff->updatesInAir = 0;
    onOff->limitEnabled = 0;
    onOff->frameAngleStepLimit = 0;
    onOff->angleBits = 0;
    SetOnOffObjectForcedState(onOff, 0);
}

// The step of state 6: on a sliding rail, gravity along the rail (scaled by slideGravityScale)
// drives the player, the push kept within a ramp toward the rail's slide speed limit either way.
// Then the default steering.
void StepPlayerAlongTarget(Player* self)
{
    Vec4 dir;
    Vec4 force;
    Vec4 scaleSlot;
    f32 bounds[2];
    if (self->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
        Rail* rail = self->targetTrack;
        if (rail->slides != 0) {
            PathCurve* shape = rail->curve;
            if (shape->vt->sampleAtTime != 0) {
                shape->vt->sampleAtTime(shape, self->trackPos, 0, &dir);
            }
            TransformDirectionBetweenFrames((PlacedObject*)rail->parent, 0, &dir, &dir);
            // Gravity's pull along the rail, held to what keeps the speed within the limit, less
            // the part of it gravity applies already.
            f32 down = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(dir), Vu0::Q(self->gravity)));
            f32 along = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(dir), Vu0::Q(self->velocity)));
            float* ramp = g_railSpeedRamp;
            ApproachValueWithRamp(along, rail->slideSpeedLimit, g_gameClock.dt, (RampProfile*)ramp, &bounds[0]);
            ApproachValueWithRamp(along, -rail->slideSpeedLimit, g_gameClock.dt, (RampProfile*)ramp, &bounds[1]);
            f32 push = ClampBetween(rail->slideGravityScale * down, bounds[1], bounds[0]);
            Vu0::Q(scaleSlot) = Vu0::FromFloat(push - down);
            Vu0::Q(force) = Vu0::MulX(Vu0::Q(dir), Vu0::Q(scaleSlot));
            AddColliderForce(self, &force);
        }
    }
    ApplyPlayerDefaultSteering(self);
}

// Whether no guard squad of the world (up to MAX_GUARD_SQUADS) is searching or alerted; true when
// there are no squads.
s32 HasNoAlertedGuardSquad(Player* self)
{
    void* squads[MAX_GUARD_SQUADS];
    s32 count = GatherObjectsById(self->world, OBJECT_SEARCH_WORLD, OBJECT_CLASS_GUARD_SQUAD, 0, MAX_GUARD_SQUADS, squads);
    for (s32 i = 0; i < count; i++) {
        GuardSquad* squad = (GuardSquad*)squads[i];
        s32 state = squad->state;
        // Searching or alerted, tested as below EMPTY then above CALM (a test of the two states,
        // and the two bounds in one condition, change the code).
        if (state < AGENT_SQUAD_STATE_EMPTY) {
            if (state > AGENT_SQUAD_STATE_CALM) {
                return 0;
            }
        }
    }
    return 1;
}
