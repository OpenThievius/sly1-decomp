// SPDX-License-Identifier: CC0-1.0
// The Circle moves (PLAYER_STATE_CONTEXT): choosing what the player sneaks along, hides in, leaps to or grabs,
// and the moves on a sneak curve or point, in a barrel, invisible, on a spire and on a rail.
#include "common.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "class_id.h"
#include "attack_kind.h"
#include "player_state.h"
#include "controllable.h"
#include "camera_zone.h"
#include "game_clock.h"
#include "guard_squad.h"
#include "agent_state.h"
#include "pose_source.h"
#include "animation.h"
#include "vu0.h"
#include "camera.h"
#include "world.h"
#include "game_progress.h"
#include "pad_record.h"
#include "ramp_profile.h"
#include "fpu.h"
#include "object_finder.h"
#include "point_object.h"
#include "path_curve_object.h"
#include "transform_object.h"
#include "barrel.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/collectible.h"
#include "functions/camera_zone.h"
#include "functions/oscillator.h"
#include "functions/path_curve.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_aim.h"
#include "functions/player_swing.h"
#include "functions/player_blend.h"
#include "functions/player_air.h"
#include "functions/climbable.h"
#include "functions/sneak_targets.h"
#include "functions/character.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "functions/curve_segment.h"
#include "functions/collider.h"
#include "functions/sound_system.h"
#include "functions/aim_spot.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/player_target.h"
#include "functions/render_frame.h"
#include "libm.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "normalize.h"

// What FindLocalMinimum passes the functions that score landing on a target, at a place along it.
struct LandingScoreContext {
    Player* player;
    BaseObject* target;
    Vec4 velocity;          // the velocity he leaps with
};

// What it passes ScoreGrabLeapTime: a leap that brings the cane to a point.
struct GrabLeapScoreContext {
    Player* player;
    PlacedObject* frame;    // the object point is in the frame of
    Vec4 point;
};

// What it passes ScoreClimbableAt.
struct ClimbableScoreContext {
    Player* player;
    Climbable* climbable;
};

// What the player can choose with Circle.
enum PlayerTargetKind {
    PLAYER_TARGET_KIND_NONE = -1,
    PLAYER_TARGET_KIND_SNEAK_CURVE = 0,
    PLAYER_TARGET_KIND_SNEAK_POINT = 1,
    PLAYER_TARGET_KIND_BARREL = 2,
    PLAYER_TARGET_KIND_SPIRE = 3,
    PLAYER_TARGET_KIND_RAIL = 4,
    PLAYER_TARGET_KIND_VAULT = 5,
    PLAYER_TARGET_KIND_HOOK = 6,
    PLAYER_TARGET_KIND_CLIMBABLE = 7,
};

#define MAX_GUARD_SQUADS 64
// CameraZone::controllerPriority of the player's own camera zone.
#define PLAYER_CAMERA_ZONE_PRIORITY 3

f32 g_nearbyTargetRange = 150.0f;
f32 g_railEdgeInset = 50.0f;
f32 g_caneReach = 250.0f;
f32 g_grabTargetMaxDistance = 1000.0f;
f32 g_sneakTargetCostWeight = 1.25f;
f32 g_leapGapCostWeight = 2.0f;
f32 g_vaultUseDistance = 250.0f;
f32 g_railLandingRampTime = 0.2f;
f32 g_leapTargetMaxCost = 2500.0f;
f32 g_spireTargetBias = -250.0f;
f32 g_railTargetBias = 0.0f;
f32 g_hookTargetBias = 0.0f;
f32 g_climbableTargetBias = 1250.0f;
f32 g_sneakCurveTargetBias = 500.0f;
f32 g_sneakPointTargetBias = 500.0f;
f32 g_repeatTargetPenalty = 1000.0f;
f32 g_sneakPointSearchStep = 100.0f;
f32 g_sneakCurveSearchStep = 100.0f;
f32 g_sneakApproachRampTime = 0.3f;
f32 g_sneakMoveSpeed = 25.0f;
f32 g_sneakStickGain = 1.5f;
f32 g_contextEnterTurnLimit = 0.25f;
f32 g_invisibleMoveStickScale = 0.5f;
f32 g_railEdgeRampTime = 0.2f;
FollowCameraSettings g_playerCameraZoneSettings = {
    0.0f, {},
    { { { 0.0f, 1.0f, 0.0f } }, { { -225.0f, 1.0f, 0.0f } }, { { 20.0f, 1.0f, 0.0f } } },
    { { -F32_MAX, F32_MAX }, { -F32_MAX, F32_MAX }, { -F32_MAX, F32_MAX } },
    0.0f, 0.0f, 1.0f, 0.0f, 1.0f, {},
    1.0f, 1.0f, 1.0f, {},
    1.0f, 1.0f, {},
};
RampProfileHead g_railSlideSpeedRamp = { 2500.0f, 0.0f, 1.0f };

// Circle on the ground: chooses the nearest thing the player can sneak along or round, grab or open, or
// invisibility when there is nothing near and he has it. Only target counts, when given. Takes it up and
// returns the sub-state to enter, with its PlayerContextMode, or PLAYER_SUBSTATE_NONE for nothing.
s32 ChooseNearbyPlayerTarget(Player* self, void* target, s32* contextMode)
{
    Vec4 localPos;
    Vec4 nearest;
    f32 curveLength;
    f32 grabLength;
    s32 kind = PLAYER_TARGET_KIND_NONE;
    f32 best = target ? -F32_MAX : g_nearbyTargetRange;
    HookSpot* hookSpot;
    SneakCurve* sneakCurve;
    Barrel* barrel;
    SneakPoint* sneakPoint;
    Climbable* climbable;
    Vault* targetVault;
    f32 sneakCurveLength;
    f32 climbableLength;
    f32 dist;

    for (SneakCurve* candidateCurve = (SneakCurve*)g_sneakCurveList.head; candidateCurve;
         candidateCurve = (SneakCurve*)candidateCurve->link.next) {
        TransformPointBetweenFrames(NULL, candidateCurve->parent, &self->worldPos, &localPos);
        PathCurve* curve = candidateCurve->curve;
        if (curve->vt->findNearestPoint) {
            curve->vt->findNearestPoint(curve, &localPos, NULL, &nearest, NULL, NULL, &curveLength);
        }
        f32 distance = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(localPos), Vu0::Q(nearest))));
        if (distance < best || candidateCurve == target) {
            sneakCurveLength = curveLength;
            best = MinF(best, distance);
            sneakCurve = candidateCurve;
            kind = PLAYER_TARGET_KIND_SNEAK_CURVE;
        }
    }
    for (SneakPoint* candidatePoint = (SneakPoint*)g_sneakPointList.head; candidatePoint;
         candidatePoint = (SneakPoint*)candidatePoint->link.next) {
        ConvertPositionToWorld(candidatePoint, &localPos);
        dist = Vu0::Distance(localPos, self->worldPos);
        dist = fabsf(dist - candidatePoint->circleRadius);
        if (dist < best || candidatePoint == target) {
            best = MinF(best, dist);
            sneakPoint = candidatePoint;
            kind = PLAYER_TARGET_KIND_SNEAK_POINT;
        }
    }
    for (Barrel* candidateBarrel = (Barrel*)g_barrelList.head; candidateBarrel;
         candidateBarrel = (Barrel*)candidateBarrel->listLink.next) {
        dist = Vu0::Distance(candidateBarrel->worldPos, self->worldPos);
        dist = fabsf(dist - candidateBarrel->ringRadius);
        if (dist < best || candidateBarrel == target) {
            barrel = candidateBarrel;
            best = MinF(best, dist);
            kind = PLAYER_TARGET_KIND_BARREL;
        }
    }
    // A hook or climbable must be within the cane's reach, and then beats all of the above.
    for (AimSpot* spot = (AimSpot*)g_aimSpotList.list.head; spot; spot = (AimSpot*)spot->link.next) {
        if (spot != self->releasedHook && (spot->attackMask & ATTACK_KIND_HOOK) && (!target || spot == target)
            && IsObjectOfKind(spot, CLASS_HOOK_SPOT)) {
            GetObjectWorldPosition(spot, &localPos);
            f32 distance = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(localPos), Vu0::Q(self->worldPos)))) - g_caneReach;
            if (distance < MinF(best, 0.0f) || spot == target) {
                best = MinF(best, distance);
                hookSpot = (HookSpot*)spot;
                kind = PLAYER_TARGET_KIND_HOOK;
            }
        }
    }
    for (Climbable* candidateClimbable = (Climbable*)g_climbableList.head; candidateClimbable;
         candidateClimbable = (Climbable*)candidateClimbable->link.next) {
        TransformPointBetweenFrames(NULL, candidateClimbable->parent, &self->worldPos, &localPos);
        PathCurve* curve = candidateClimbable->curve;
        if (curve->vt->findNearestPoint) {
            curve->vt->findNearestPoint(curve, &localPos, NULL, &nearest, NULL, NULL, &grabLength);
        }
        TransformPointBetweenFrames(candidateClimbable->parent, NULL, &nearest, &nearest);
        f32 distance = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(nearest), Vu0::Q(self->worldPos)))) - g_caneReach;
        if (distance < MinF(best, 0.0f) || candidateClimbable == target) {
            best = MinF(best, distance);
            climbableLength = grabLength;
            climbable = candidateClimbable;
            kind = PLAYER_TARGET_KIND_CLIMBABLE;
        }
    }
    World* world = self->world;
    s32 bottlesFound = g_currentLevel->clueBottlesFound;
    // The vault beats everything, once every clue bottle is found.
    Vault* vault = world->vault;
    if (vault && bottlesFound >= world->clueBottleCount && !IsLastVaultLocked(vault->reward)) {
        GetObjectWorldPosition(self->world->vault->usePoint, &localPos);
        dist = Vu0::Distance(localPos, self->worldPos);
        if (dist < g_vaultUseDistance || self->world->vault == target) {
            kind = PLAYER_TARGET_KIND_VAULT;
            targetVault = self->world->vault;
        }
    }
    s32 subState;
    switch (kind) {
    case PLAYER_TARGET_KIND_SNEAK_CURVE:
        *contextMode = sneakCurve->sneakMode;
        subState = PLAYER_SUBSTATE_CONTEXT_ENTER;
        self->sneakCurve = sneakCurve;
        self->sneakCurvePos = sneakCurveLength;
        break;
    case PLAYER_TARGET_KIND_SNEAK_POINT:
        *contextMode = sneakPoint->sneakMode;
        subState = PLAYER_SUBSTATE_CONTEXT_ENTER;
        self->sneakPoint = sneakPoint;
        break;
    case PLAYER_TARGET_KIND_BARREL:
        *contextMode = PLAYER_CONTEXT_MODE_SNEAK_REVERSED;
        subState = PLAYER_SUBSTATE_CONTEXT_ENTER;
        self->barrel = barrel;
        break;
    case PLAYER_TARGET_KIND_HOOK:
        self->swingHook = hookSpot;
        self->aimTarget = hookSpot;
        self->climbable = NULL;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        *contextMode = PLAYER_CONTEXT_MODE_REACH;
        subState = PLAYER_SUBSTATE_CONTEXT_IDLE;
        break;
    case PLAYER_TARGET_KIND_CLIMBABLE:
        self->climbable = climbable;
        self->climbGrabPos = climbableLength;
        self->swingHook = NULL;
        self->aimTarget = NULL;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        *contextMode = PLAYER_CONTEXT_MODE_REACH;
        subState = PLAYER_SUBSTATE_CONTEXT_IDLE;
        break;
    case PLAYER_TARGET_KIND_VAULT:
        *contextMode = PLAYER_CONTEXT_MODE_VAULT;
        subState = PLAYER_SUBSTATE_CONTEXT_IDLE;
        self->vault = targetVault;
        break;
    default:
        if (GetUsableVaultRewards() & (VAULT_REWARD_INVISIBILITY | VAULT_REWARD_INVISIBLE_MOVE)) {
            *contextMode = PLAYER_CONTEXT_MODE_INVISIBLE;
            subState = PLAYER_SUBSTATE_CONTEXT_IDLE;
        } else {
            *contextMode = PLAYER_CONTEXT_MODE_NONE;
            subState = PLAYER_SUBSTATE_NONE;
        }
        break;
    }
    return subState;
}

// A leap in reach costs at most LEAP_COST_CAP. One out of reach costs more, by how far it misses.
#define LEAP_COST_CAP 1000000.0f
#define LEAP_COST_UNREACHABLE 1010000.0f
// How far ahead, in seconds, a landing follows the target's motion.
#define TARGET_MAX_LEAD_TIME 0.15f
// The search for the time of a leap to a hook or climbable, in seconds.
#define LEAP_TIME_GUESS 0.5f
#define LEAP_TIME_STEP 0.25f
#define LEAP_TIME_MIN 0.25f
#define LEAP_TIME_MAX 3.0f
// The searches along climbables and sneak curves, which keep off their ends.
#define CLIMB_SEARCH_STEP 100.0f
#define CLIMB_EDGE_INSET 50.0f
#define CURVE_EDGE_INSET 30.0f
// Sneaking: the least push of the stick, and the speeds that pick the SneakPhase.
#define SNEAK_STICK_DEAD_ZONE 0.2f
#define SNEAK_FAST_SPEED 45.0f
#define SNEAK_DRIFT_SPEED 20.0f
// IsLeapArcBlocked's step in seconds, and how near the arc's end, and the point after it, a hit does not count.
#define OBSTRUCTION_TIME_STEP 0.1f
#define OBSTRUCTION_END_SLACK 100.0f
#define OBSTRUCTION_AFTER_SLACK 50.0f
#define RAIL_FOOT_LIFT 5.0f             // the foot lift the rail's foot probes measure with

// Scores a leap that starts with launchVel and lands on targetPos, in the frame of an object that moves:
// how hard he must be steered to get there. targetStep is the velocity he then walks with. Stores the leap's
// time and cost, and where and how fast he lands, in the outputs that are not null.
void ScorePlayerLanding(Player* self, Vec4* launchVel, PlacedObject* frame, Vec4* targetPos, Vec4* targetStep,
                        f32* outTime, f32* outCost, Vec4* outPoint, Vec4* outVel)
{
    Vec4 vel;
    Vec4 reach;
    Vec4 startAccel;
    Vec4 endAccel;
    Vec4 lead;
    f32 arrival;
    // Out of reach: the nearer he gets to the height, the less it costs.
    ComputeObjectMotionInFrame(frame, NULL, targetPos, &vel, NULL, NULL, NULL);
    if (SolveArrivalTimeAtHeight(self, self->probeVertex, launchVel, targetPos, &vel, &arrival) == 0) {
        f32 rise = launchVel->z - vel.z;
        f32 gravity = self->gravity.z;
        f32 apexTime = -rise / gravity;
        f32 riseTime = MaxF(apexTime, 0.0f);
        f32 apexAboveTarget = self->probeVertex->z - targetPos->z + (gravity * (riseTime * 0.5f) * riseTime + rise * riseTime);
        if (outTime) {
            *outTime = riseTime;
        }
        if (outCost) {
            *outCost = LEAP_COST_UNREACHABLE - apexAboveTarget;
        }
        return;
    }
    Vu0::Set(lead, Vu0::FromFloat(Lesser(arrival, TARGET_MAX_LEAD_TIME)));
    Vu0::Set(reach, Vu0::MulAddX(Vu0::Q(*targetPos), Vu0::Q(vel), Vu0::Q(lead)));
    if (targetStep) {
        Vu0::V(vel) = Vu0::Add(Vu0::Vec::Of(vel), Vu0::Vec::Of(*targetStep));
    }
    if (outTime) {
        *outTime = arrival;
    }
    if (outCost) {
        // The change of velocity along the ground that the arc asks of him.
        EvaluateHermiteVectorSegment(arrival, 0.0f, 1.0f, self->probeVertex, launchVel, &reach, &vel, NULL, NULL, &startAccel);
        f32 startPush = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(startAccel), Vu0::Q(startAccel))));
        EvaluateHermiteVectorSegment(arrival, arrival, 1.0f, self->probeVertex, launchVel, &reach, &vel, NULL, NULL, &endAccel);
        f32 endPush = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(endAccel), Vu0::Q(endAccel))));
        *outCost = MinF((startPush + endPush) * (arrival * 0.5f), LEAP_COST_CAP);
    }
    if (outPoint) {
        *outPoint = reach;
    }
    if (outVel) {
        *outVel = vel;
    }
}

// Finds where the player lands on a rail at a curve time, and the velocity he then walks with.
void PlaceOnRail(Player* self, Rail* rail, Vec4* outPoint, Vec4* outStep, f32 time)
{
    Vec4 localPoint;
    Vec4 localDir;
    Vec4 worldPoint;
    Vec4 worldDir;
    Vec4 stick;
    RampProfile edgeRamp;
    f32 lo;
    f32 hi;
    PathCurve* curve = rail->curve;
    if (curve->vt->sampleAtTime) {
        curve->vt->sampleAtTime(curve, time, &localPoint, &localDir);
    }
    TransformPointBetweenFrames(rail->parent, NULL, &localPoint, &worldPoint);
    TransformDirectionBetweenFrames(rail->parent, NULL, &localDir, &worldDir);
    // He lands walking the way the stick is pushed, unless the rail ends too soon to stop.
    ComputePolarOffset(&stick, self->stickHeading,
                       Vu0::ToFloat(Vu0::Length(Vu0::Q(self->railClips[GAIT_CLIP(GAIT_SLOPE_LEVEL,
                                                                                 GAIT_SPEED_FAST)].velocity)))
                       * self->stickLevel, 0.0f);
    f32 along = Vu0::ToFloat(Vu0::Dot(Vu0::Q(stick), Vu0::Q(worldDir)));
    f32 distance = rail->curve->vt->lengthAtTime(rail->curve, time);
    edgeRamp.ramp.endSpeed = -self->railClips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_SLOW)].velocity.x;
    edgeRamp.ramp.maxSpeed = -self->railClips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_FAST)].velocity.x;
    edgeRamp.ramp.rampTime = g_railLandingRampTime;
    ApproachValueWithRamp(distance, g_railEdgeInset, g_gameClock.dt, &edgeRamp.ramp, &lo);
    ApproachValueWithRamp(distance, rail->curve->vt->endLength(rail->curve) - g_railEdgeInset, g_gameClock.dt,
                          &edgeRamp.ramp, &hi);
    *outPoint = worldPoint;
    f32 clamped = ClampBetween(along, lo, hi);
    Vu0::Q(*outStep) = Vu0::MulX(Vu0::Q(worldDir), Vu0::Scalar(clamped));
}

// The cost of landing on a rail at a curve time; a FindLocalMinimum function, like the ones below.
f32 ScoreRailAt(void* context, f32 time)
{
    LandingScoreContext* search = (LandingScoreContext*)context;
    Vec4 point;
    Vec4 step;
    f32 cost;
    PlaceOnRail(search->player, (Rail*)search->target, &point, &step, time);
    ScorePlayerLanding(search->player, &search->velocity, search->target->parent, &point, &step, NULL, &cost, NULL, NULL);
    return cost;
}

// The cost of landing on a sneak point, at a place round its circle.
f32 ScoreSneakPointAt(void* context, f32 place)
{
    LandingScoreContext* search = (LandingScoreContext*)context;
    Vec4 point;
    f32 cost;
    ComputePlaceOnSneakPoint((SneakPoint*)search->target, &point, NULL, place);
    ScorePlayerLanding(search->player, &search->velocity, search->target->parent, &point, NULL, NULL, &cost, NULL, NULL);
    return cost;
}

// The cost of landing on a sneak curve, at an arc length.
f32 ScoreSneakCurveAt(void* context, f32 length)
{
    LandingScoreContext* search = (LandingScoreContext*)context;
    Vec4 point;
    f32 cost;
    ComputePlaceOnSneakCurve((SneakCurve*)search->target, &point, NULL, length);
    ScorePlayerLanding(search->player, &search->velocity, search->target->parent, &point, NULL, NULL, &cost, NULL, NULL);
    return cost;
}

// Scores a leap that brings the cane to a point of an object after a time, by the sideways push it takes.
// Stores the cost, and where and how fast the player ends, in the outputs that are not null.
void ScorePlayerGrabLeap(Player* self, PlacedObject* frame, f32 time, Vec4* point, f32* outCost, Vec4* outPoint, Vec4* outVel)
{
    Vec4 fallPos;
    Vec4 targetPos;
    Vec4 toTarget;
    Vec4 sideAccel;
    Vec4 vel;
    Vu0::Set(fallPos, Vu0::MulAddX2(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(time),
                                    Vu0::Q(self->gravity), Vu0::Scalar(time * (time * 0.5f))));
    targetPos = *point;
    TransformStateAhead(frame, NULL, time, &targetPos, NULL, NULL, NULL);
    Vu0::Set(toTarget, Vu0::Sub(Vu0::Q(targetPos), Vu0::Q(fallPos)));
    // The cane reaches it without any push.
    f32 reach = g_caneReach;
    f32 distanceSquared = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(toTarget), Vu0::Q(toTarget)));
    if (distanceSquared < reach * reach) {
        if (outCost) {
            *outCost = Fpu::Sqrt(distanceSquared) - reach;
        }
        if (outPoint) {
            *outPoint = fallPos;
        }
        if (outVel) {
            Vu0::Q(*outVel) = Vu0::MulAddX(Vu0::Q(self->velocity), Vu0::Q(self->gravity), Vu0::Scalar(time));
        }
        return;
    }
    // Out of reach, too high or too low.
    f32 heightGap = fabsf(toTarget.z);
    if (reach < heightGap || time == 0.0f) {
        if (outCost) {
            *outCost = heightGap + LEAP_COST_UNREACHABLE;
        }
        if (outPoint) {
            *outPoint = fallPos;
        }
        if (outVel) {
            Vu0::Q(*outVel) = Vu0::MulAddX(Vu0::Q(self->velocity), Vu0::Q(self->gravity), Vu0::Scalar(time));
        }
        return;
    }
    // A sideways push that brings him within reach in time.
    toTarget.z = 0.0f;
    f32 sideDistance = NormalizeVector(toTarget, g_zeroVector);
    f32 gap = sideDistance - Fpu::Sqrt(g_caneReach * g_caneReach - heightGap * heightGap);
    Vu0::Set(sideAccel, Vu0::MulX(Vu0::Q(toTarget), Vu0::Scalar((2.0f * gap) / (time * time))));
    Vu0::Set(vel, Vu0::MulAddX2(Vu0::Q(self->velocity), Vu0::Q(self->gravity), Vu0::Scalar(time),
                                Vu0::Q(sideAccel), Vu0::Scalar(time)));
    if (outCost) {
        *outCost = MinF((2.0f * g_leapGapCostWeight) * gap / time, LEAP_COST_CAP);
    }
    if (outPoint) {
        Vu0::Q(*outPoint) = Vu0::MulAddX(Vu0::Q(fallPos), Vu0::Q(sideAccel), Vu0::Scalar(time * (time * 0.5f)));
    }
    if (outVel) {
        Vu0::Q(*outVel) = Vu0::MulAddX2(Vu0::Q(self->velocity), Vu0::Q(self->gravity), Vu0::Scalar(time),
                                        Vu0::Q(sideAccel), Vu0::Scalar(time));
    }
}

// The cost of a leap to a point that takes a given time.
f32 ScoreGrabLeapTime(void* context, f32 time)
{
    GrabLeapScoreContext* args = (GrabLeapScoreContext*)context;
    f32 score;
    ScorePlayerGrabLeap(args->player, args->frame, time, &args->point, &score, NULL, NULL);
    return score;
}

// The cost of the cheapest leap to a climbable at an arc length.
f32 ScoreClimbableAt(void* context, f32 length)
{
    ClimbableScoreContext* search = (ClimbableScoreContext*)context;
    Vec4 point;
    GrabLeapScoreContext args;
    f32 cost;
    Climbable* climbable = search->climbable;
    PathCurve* curve = climbable->curve;
    if (curve->vt->sampleAtLength) {
        curve->vt->sampleAtLength(curve, length, &point, NULL);
    }
    args.player = search->player;
    args.frame = climbable->parent;
    args.point = point;

    FindLocalMinimum(ScoreGrabLeapTime, &args, LEAP_TIME_GUESS, LEAP_TIME_STEP, LEAP_TIME_MIN, LEAP_TIME_MAX, NULL, &cost);
    return cost;
}

// Whether anything is in the way of a leap from start to end, and from there to afterPoint unless it is null.
s32 IsLeapArcBlocked(f32 duration, Collider* self, ColliderFilterFn filter, void* filterContext, Vec4* start,
                     Vec4* startVel, Vec4* end, Vec4* endVel, Vec4* afterPoint)
{
    Vec4 lo;
    Vec4 hi;
    Vec4 prevPoint;
    Vec4 point;
    ColliderSpan hit;
    s32 count;
    Collider** colliders;
    PushBackMemoryMark();
    if (afterPoint) {
        Vu0::Q(lo) = Vu0::Min(Vu0::Q(*start), Vu0::Min(Vu0::Q(*end), Vu0::Q(*afterPoint)));
        Vu0::Q(hi) = Vu0::Max(Vu0::Q(*start), Vu0::Max(Vu0::Q(*end), Vu0::Q(*afterPoint)));
    } else {
        lo = *start;
        hi = *end;
    }
    GatherCollidersInBox(self->world, self, &lo, &hi, filter, filterContext, &count, &colliders);
    f32 t = 0.0f;
    for (;;) {
        EvaluateHermiteVectorSegment(duration, t, 1.0f, start, startVel, end, endVel, &point, NULL, NULL);
        if (t != 0.0f && FindFirstColliderOnSegment(0, &prevPoint, &point, count, colliders, &hit)) {
            if (Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(hit.point[0]), Vu0::Q(*end)))) > OBSTRUCTION_END_SLACK) {
                break;
            }
        }
        prevPoint = point;
        if (t == duration) {
            break;
        }
        t = MinF(duration, t + OBSTRUCTION_TIME_STEP);
    }
    // The way on from its end to the hook or climbable must be clear too.
    if (afterPoint && FindFirstColliderOnSegment(0, &prevPoint, afterPoint, count, colliders, &hit)) {
        if (hit.time[1] != 1.0f) {
            if (Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(hit.point[0]), Vu0::Q(*afterPoint)))) > OBSTRUCTION_AFTER_SLACK) {
                t = duration - 1.0f;
            }
        }
    }
    PopBackMemoryMark();
    return t < duration;
}

// The cost of a target with the bias of its kind, and a penalty for the one the player has just left.
f32 BiasLeapTargetCost(Player* self, void* target, f32 cost, f32 bias)
{
    f32 total = cost + bias;
    if (target == self->penalizedTarget) {
        total += g_repeatTargetPenalty;
    }
    return total;
}

static inline f32 DistanceSquared(const Vec4& a, const Vec4& b)
{
    Vu0::Vec d = Vu0::Sub(Vu0::Vec::Of(a), Vu0::Vec::Of(b));
    return Vu0::ToFpuFloat(Vu0::Dot(d, d));
}

static inline f32 Distance(const Vec4& a, const Vec4& b)
{
    return Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(a), Vu0::Q(b))));
}

// Circle in the air: chooses the cheapest thing in reach for the player to leap to. Only target counts, when
// given, whatever it costs. Takes it up, sets the leap's landing and returns the sub-state of the leap;
// with nothing to leap to, refuses with a sound and returns the sub-state he is in.
s32 ChoosePlayerLeapTarget(Player* self, BaseObject* target)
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
    SpirePoint* bestSpire;
    Rail* bestRail;
    SneakPoint* bestPoint;
    SneakCurve* bestCurve;
    HookSpot* bestHook;
    Climbable* bestClimb;
    f32 bestRailT;
    f32 bestPointPlace;
    f32 bestCurveLength;
    f32 bestClimbLength;

    f32 bestCost = target ? -F32_MAX : F32_MAX;
    f32 bestLeapTime = 0.0f;
    // Spires.
    ComputeLeapLaunchVelocity(self, &launchVel);
    for (SpirePoint* candidate = (SpirePoint*)self->world->spirePoints.head; candidate;
         candidate = (SpirePoint*)candidate->link.next) {
        ConvertPositionToWorld(candidate, &targetPos);
        if (candidate != target && candidate->maxHeightAbove < self->pos.z - targetPos.z) {
            continue;
        }
        ScorePlayerLanding(self, &launchVel, candidate->parent, &targetPos, NULL, &leapTime, &cost, &landPoint, &landVel);
        landVel.z = launchVel.z + leapTime * self->gravity.z;
        if (candidate != target) {
            if (cost >= g_leapTargetMaxCost) {
                continue;
            }
            cost = BiasLeapTargetCost(self, candidate, cost, g_spireTargetBias);
            if (bestCost <= cost) {
                continue;
            }
            if (IsLeapArcBlocked(leapTime, self, NULL, NULL, self->probeVertex, &launchVel, &landPoint, &landVel, NULL)) {
                continue;
            }
        }
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestSpire = candidate;
        kind = PLAYER_TARGET_KIND_SPIRE;
        bestCost = MinF(bestCost, cost);
        bestLeapTime = leapTime;
    }
    // Rails, each at its cheapest place.
    for (Rail* rail = (Rail*)self->world->rails.head; rail; rail = (Rail*)rail->link.next) {
        Vec4 nearestPos;
        LandingScoreContext ctx;
        Vec4 railOffset;
        TransformPointBetweenFrames(NULL, rail->parent, self->probeVertex, &targetPos);
        if (rail->curve->vt->findNearestPoint) {
            rail->curve->vt->findNearestPoint(rail->curve, &targetPos, NULL, &nearestPos, NULL, &railStartT, NULL);
        }
        TransformPointBetweenFrames(rail->parent, NULL, &nearestPos, &nearestPos);
        if (rail != target && rail->maxHeightAbove < self->pos.z - nearestPos.z) {
            continue;
        }
        ctx.player = self;
        ctx.target = rail;
        ctx.velocity = launchVel;
        f32 start = railStartT;
        f32 step = GetPathCurveSearchStep(rail->curve);
        f32 lo = rail->curve->vt->timeAtLength(rail->curve, g_railEdgeInset);
        FindLocalMinimum(ScoreRailAt, &ctx, start, step, lo,
                         rail->curve->vt->timeAtLength(rail->curve, rail->curve->vt->endLength(rail->curve) - g_railEdgeInset),
                         &railBestT, &cost);
        if (rail != target) {
            if (cost >= g_leapTargetMaxCost) {
                continue;
            }
            cost = BiasLeapTargetCost(self, rail, cost, g_railTargetBias);
            if (bestCost <= cost) {
                continue;
            }
        }
        PlaceOnRail(self, rail, &nearestPos, &railOffset, railBestT);
        ScorePlayerLanding(self, &launchVel, rail->parent, &nearestPos, &railOffset, &leapTime, NULL, &landPoint, &landVel);
        landVel.z = launchVel.z + leapTime * self->gravity.z;
        if (rail != target && IsLeapArcBlocked(leapTime, self, NULL, NULL, self->probeVertex, &launchVel,
                                             &landPoint, &landVel, NULL)) {
            continue;
        }
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestRail = rail;
        kind = PLAYER_TARGET_KIND_RAIL;
        bestCost = MinF(bestCost, cost);
        bestLeapTime = leapTime;
        bestRailT = railBestT;
    }
    // Hooks, each by its cheapest leap.
    for (AimSpot* candidate = (AimSpot*)g_aimSpotList.list.head; candidate; candidate = (AimSpot*)candidate->link.next) {
        if (candidate != target) {
            if (target) {
                continue;
            }
            if (candidate == self->releasedHook) {
                continue;
            }
            if ((candidate->attackMask & ATTACK_KIND_HOOK) == 0) {
                continue;
            }
            if (!IsObjectOfKind(candidate, CLASS_HOOK_SPOT)) {
                continue;
            }
        }
        GetObjectWorldPosition(candidate, &targetPos);
        if (candidate != target) {
            if (((HookSpot*)candidate)->maxHeightAbove < self->pos.z - targetPos.z) {
                continue;
            }
            s32 tooFar = g_grabTargetMaxDistance * g_grabTargetMaxDistance < DistanceSquared(targetPos, self->worldPos);
            if (tooFar) {
                continue;
            }
        }
        GrabLeapScoreContext args;
        Vec4 targetWorldPos;
        args.player = self;
        args.frame = candidate->parent;
        args.point = candidate->pos;
        FindLocalMinimum(ScoreGrabLeapTime, &args, LEAP_TIME_GUESS, LEAP_TIME_STEP, LEAP_TIME_MIN,
                         LEAP_TIME_MAX, &leapTime, &cost);
        ScorePlayerGrabLeap(self, args.frame, leapTime, &args.point, NULL, &landPoint, &landVel);
        if (candidate != target) {
            if (cost >= g_leapTargetMaxCost) {
                continue;
            }
            cost = BiasLeapTargetCost(self, candidate, cost, g_hookTargetBias);
            if (bestCost <= cost) {
                continue;
            }
            TransformPointBetweenFrames(args.frame, NULL, &args.point, &targetWorldPos);
            if (IsLeapArcBlocked(leapTime, self, NULL, NULL, &self->worldPos, &self->velocity, &landPoint,
                                 &landVel, &targetWorldPos)) {
                continue;
            }
        }
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestLandPoint.z -= PLAYER_FOOT_DEPTH;
        bestHook = (HookSpot*)candidate;
        kind = PLAYER_TARGET_KIND_HOOK;
        bestCost = MinF(cost, bestCost);
        bestLeapTime = leapTime;
    }
    // Climbables, each at its cheapest place by its cheapest leap.
    for (Climbable* candidate = (Climbable*)g_climbableList.head; candidate; candidate = (Climbable*)candidate->link.next) {
        Vec4 nearestPos;
        ClimbableScoreContext nearSearch;
        GrabLeapScoreContext args;
        Vec4 targetWorldPos;
        TransformPointBetweenFrames(NULL, candidate->parent, &self->worldPos, &targetPos);
        if (candidate->curve->vt->findNearestPoint) {
            candidate->curve->vt->findNearestPoint(candidate->curve, &targetPos, NULL, &nearestPos, NULL, NULL,
                                                   &climbStartLength);
        }
        TransformPointBetweenFrames(candidate->parent, NULL, &nearestPos, &nearestPos);
        if (candidate != target) {
            if (candidate->maxHeightAbove < self->pos.z - nearestPos.z) {
                continue;
            }
            s32 tooFar = g_grabTargetMaxDistance < Distance(nearestPos, self->worldPos);
            if (tooFar) {
                continue;
            }
        }
        nearSearch.player = self;
        nearSearch.climbable = candidate;
        FindLocalMinimum(ScoreClimbableAt, &nearSearch, climbStartLength, CLIMB_SEARCH_STEP, CLIMB_EDGE_INSET,
                         candidate->curve->vt->endLength(candidate->curve) - CLIMB_EDGE_INSET, &climbBestLength,
                         &cost);
        if (candidate != target) {
            if (cost >= g_leapTargetMaxCost) {
                continue;
            }
            cost = BiasLeapTargetCost(self, candidate, cost, g_climbableTargetBias);
            if (bestCost <= cost) {
                continue;
            }
        }
        args.player = self;
        args.frame = candidate->parent;
        if (candidate->curve->vt->sampleAtLength) {
            candidate->curve->vt->sampleAtLength(candidate->curve, climbBestLength, &args.point, NULL);
        }
        FindLocalMinimum(ScoreGrabLeapTime, &args, LEAP_TIME_GUESS, LEAP_TIME_STEP, LEAP_TIME_MIN,
                         LEAP_TIME_MAX, &leapTime, NULL);
        ScorePlayerGrabLeap(self, args.frame, leapTime, &args.point, NULL, &landPoint, &landVel);
        if (candidate != target) {
            TransformPointBetweenFrames(candidate->parent, NULL, &args.point, &targetWorldPos);
            if (IsLeapArcBlocked(leapTime, self, NULL, NULL, &self->worldPos, &self->velocity, &landPoint,
                                 &landVel, &targetWorldPos)) {
                continue;
            }
        }
        bestLandPoint = landPoint;
        kind = PLAYER_TARGET_KIND_CLIMBABLE;
        bestLandPoint.z -= PLAYER_FOOT_DEPTH;
        bestLandVel = landVel;
        bestClimb = candidate;
        bestCost = MinF(cost, bestCost);
        bestLeapTime = leapTime;
        bestClimbLength = climbBestLength;
    }
    // Sneak points, each at its cheapest place.
    for (SneakPoint* candidate = (SneakPoint*)g_sneakPointList.head; candidate; candidate = (SneakPoint*)candidate->link.next) {
        LandingScoreContext ctx;
        Vec4 fromPoint;
        const f32& weight = g_sneakTargetCostWeight;
        const f32& maxCost = g_leapTargetMaxCost;
        ConvertPositionToWorld(candidate, &targetPos);
        // Bug: here and for the curves below even target is dropped when it is too far down.
        if (candidate->maxHeightAbove < self->pos.z - targetPos.z) {
            continue;
        }
        MinimumFn scorer = ScoreSneakPointAt;
        Vu0::Set(fromPoint, Vu0::Sub(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(targetPos)).q);
        ctx.velocity = self->velocity;
        ctx.player = self;
        ctx.target = candidate;
        FindLocalMinimum(scorer, &ctx, ArctangentOfRatio(fromPoint.y, fromPoint.x) * candidate->circleRadius,
                         g_sneakPointSearchStep, -F32_MAX, F32_MAX, &pointBestPlace, &cost);
        cost *= weight;
        if (candidate != target) {
            if (cost >= maxCost) {
                continue;
            }
            cost = BiasLeapTargetCost(self, candidate, cost, g_sneakPointTargetBias);
            if (bestCost <= cost) {
                continue;
            }
        }
        ComputePlaceOnSneakPoint(candidate, &targetPos, NULL, pointBestPlace);
        ScorePlayerLanding(self, &self->velocity, candidate->parent, &targetPos, NULL, &leapTime, NULL, &landPoint, &landVel);
        landVel.z = self->velocity.z + leapTime * self->gravity.z;
        if (candidate != target && IsLeapArcBlocked(leapTime, self, NULL, NULL, self->probeVertex,
                                                  &self->velocity, &landPoint, &landVel, NULL)) {
            continue;
        }
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestPoint = candidate;
        kind = PLAYER_TARGET_KIND_SNEAK_POINT;
        bestCost = MinF(cost, bestCost);
        bestLeapTime = leapTime;
        bestPointPlace = pointBestPlace;
    }
    // Sneak curves, each at its cheapest place.
    for (SneakCurve* candidate = (SneakCurve*)g_sneakCurveList.head; candidate; candidate = (SneakCurve*)candidate->link.next) {
        Vec4 nearestPos;
        LandingScoreContext ctx;
        const f32& weight = g_sneakTargetCostWeight;
        const f32& maxCost = g_leapTargetMaxCost;
        TransformPointBetweenFrames(NULL, candidate->parent, self->probeVertex, &targetPos);
        if (candidate->curve->vt->findNearestPoint) {
            candidate->curve->vt->findNearestPoint(candidate->curve, &targetPos, NULL, &nearestPos, NULL, NULL,
                                                   &curveStartLength);
        }
        TransformPointBetweenFrames(candidate->parent, NULL, &nearestPos, &nearestPos);
        if (candidate->maxHeightAbove < self->pos.z - nearestPos.z) {
            continue;
        }
        ctx.player = self;
        ctx.velocity = self->velocity;
        ctx.target = candidate;
        FindLocalMinimum(ScoreSneakCurveAt, &ctx, curveStartLength, g_sneakCurveSearchStep, CURVE_EDGE_INSET,
                         candidate->curve->vt->endLength(candidate->curve) - CURVE_EDGE_INSET, &curveBestLength,
                         &cost);
        cost *= weight;
        if (candidate != target) {
            if (cost >= maxCost) {
                continue;
            }
            cost = BiasLeapTargetCost(self, candidate, cost, g_sneakCurveTargetBias);
            if (bestCost <= cost) {
                continue;
            }
        }
        ComputePlaceOnSneakCurve(candidate, &nearestPos, NULL, curveBestLength);
        ScorePlayerLanding(self, &self->velocity, candidate->parent, &nearestPos, NULL, &leapTime, NULL, &landPoint, &landVel);
        landVel.z = self->velocity.z + leapTime * self->gravity.z;
        if (candidate != target && IsLeapArcBlocked(leapTime, self, NULL, NULL, self->probeVertex,
                                                  &self->velocity, &landPoint, &landVel, NULL)) {
            continue;
        }
        bestCost = MinF(cost, bestCost);
        bestLandPoint = landPoint;
        bestLandVel = landVel;
        bestCurve = candidate;
        kind = PLAYER_TARGET_KIND_SNEAK_CURVE;
        bestLeapTime = leapTime;
        bestCurveLength = curveBestLength;
    }
#ifdef VERSION_EU
    // After a failed code checksum, the leap fails four times in five.
    if (g_codeChecksumFailed != 0 && RandomIntInRange(0, 100) > 20) {
        return self->subState;
    }
#else
    // After a failed code checksum, the leap fails at random once the game has run 30 to 120 s.
    if (g_codeChecksumFailed != 0 && g_gameClock.time > RandomFloatInRange(30.0f, 120.0f)) {
        return self->subState;
    }
#endif
    s32 subState;
    switch (kind) {
    case PLAYER_TARGET_KIND_SPIRE:
        self->spire = bestSpire;
        subState = PLAYER_SUBSTATE_LEAP_TO_SPIRE;
        break;
    case PLAYER_TARGET_KIND_RAIL:
        self->rail = bestRail;
        self->railTime = bestRailT;
        self->railDistance = bestRail->curve->vt->lengthAtTime(bestRail->curve, bestRailT);
        subState = PLAYER_SUBSTATE_LEAP_TO_RAIL;
        break;
    case PLAYER_TARGET_KIND_SNEAK_POINT:
        self->sneakPoint = bestPoint;
        self->sneakPointPlace = bestPointPlace;
        subState = PLAYER_SUBSTATE_LEAP_TO_POINT;
        break;
    case PLAYER_TARGET_KIND_SNEAK_CURVE:
        self->sneakCurve = bestCurve;
        self->sneakCurvePos = bestCurveLength;
        subState = PLAYER_SUBSTATE_LEAP_TO_CURVE;
        break;
    case PLAYER_TARGET_KIND_HOOK:
        self->climbable = NULL;
        self->swingHook = bestHook;
        self->aimTarget = bestHook;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        subState = PLAYER_SUBSTATE_LEAP_TO_HOOK;
        break;
    case PLAYER_TARGET_KIND_CLIMBABLE:
        self->climbable = bestClimb;
        self->climbGrabPos = bestClimbLength;
        self->swingHook = NULL;
        self->aimTarget = NULL;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        subState = PLAYER_SUBSTATE_LEAP_TO_CLIMB;
        break;
    default:
        StartSoundEffect(SOUND_EFFECT_COUNTDOWN_TICK, NULL, NULL, &self->worldPos, SOUND_DEFAULT_FAR_RANGE,
                         SOUND_DEFAULT_NEAR_RANGE, g_circleRefusedSoundVolume, 0.0f, 0.0f, NULL, NULL);
        subState = self->subState;
        break;
    }
    // Bug: with nothing to leap to, this ends the leap he is already making (into a barrel, or to a leap
    // target point) at once.
    self->landingPoseSource->endTime = g_gameClock.time + bestLeapTime;
    self->landingPoseSource->pos = bestLandPoint;
    self->landingPoseSource->pos.z += PLAYER_FOOT_DEPTH;
    self->landingPoseSource->velocity = bestLandVel;
    return subState;
}

// The player's control during a Circle move, by its PlayerContextMode.
void ControlPlayerInContext(Player* self, PadRecord* pad)
{
    f32 heading;
    s32 state = self->state;
    s32 subState = self->subState;
    switch (self->contextMode) {
    case PLAYER_CONTEXT_MODE_SNEAK:
    case PLAYER_CONTEXT_MODE_SNEAK_REVERSED: {
        Vec4 place;
        RampProfileHead ramp;
        Vec4 approach;
        Vec4 sideDir;
        Vec4 stickDir;
        Vec4 sideStep;
        Vec4 scale;
        // The place on the target nearest the player and the heading that faces it, then ease onto
        // that place at the sneak clip's speed.
        if (self->sneakCurve) {
            FindNearestPlaceOnSneakCurve(self->sneakCurve, &self->sneakCurvePos, &place, &heading);
        } else if (self->sneakPoint) {
            FindNearestPlaceOnSneakPoint(self->sneakPoint, &place, &heading);
        } else {
            FindNearestPlaceAroundBarrel(self->barrel, &place, &heading);
        }
        f32 speed;
        if (self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
            StrafeClip* clip = &self->sneakClips[STRAFE_CLIP(STRAFE_BACK, STRAFE_SIDE_RIGHT)];
            speed = Vu0::ToFloat(Vu0::Length(Vu0::Q(clip->velocity))) * self->stateAnimPlayer->speed;
        } else {
            StrafeClip* clip = &self->sneakReversedClips[STRAFE_CLIP(STRAFE_AHEAD, STRAFE_SIDE_RIGHT)];
            speed = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(clip->velocity))) * self->stateAnimPlayer->speed;
        }
        place.z = self->pos.z;
        ramp.maxSpeed = speed;
        ramp.endSpeed = 0.0f;
        ramp.rampTime = g_sneakApproachRampTime;
        ApproachPointWithRamp(Vu0::Q(self->pos), Vu0::Q(place), g_gameClock.dt, &ramp, &approach);
        // Move sideways with the stick's part along the target (none below SNEAK_STICK_DEAD_ZONE),
        // within the speed the easing leaves, and short of an open curve's ends.
        f32 sideHeading;
        if (self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
            sideHeading = heading + HALF_PI;
        } else {
            sideHeading = heading - HALF_PI;
        }
        ComputePolarOffset(&sideDir, sideHeading, 1.0f, 0.0f);
        ComputePolarOffset(&stickDir, self->stickHeading, 1.0f, 0.0f);
        f32 cosine = g_sneakStickGain * Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(sideDir), Vu0::Q(stickDir)));
        f32 side = ClampBetween(cosine, -1.0f, 1.0f);
        side *= self->stickLevel;
        if (fabsf(side) < SNEAK_STICK_DEAD_ZONE) {
            side = 0.0f;
        }
        f32 sideSpeed = side * speed;
        // Bug: limits only a move along sideDir; one the other way is negative and always passes.
        sideSpeed = MinF(Fpu::Sqrt(speed * speed - Vu0::ToFloat(Vu0::Dot(Vu0::Q(approach), Vu0::Q(approach)))), sideSpeed);
        f32 limitedSpeed;
        if (self->sneakCurve && self->sneakCurve->curve->wrap == 0) {
            f32 lo;
            f32 hi;
            ApproachValueWithRamp(self->sneakCurvePos, CURVE_EDGE_INSET, g_gameClock.dt, &ramp, &lo);
            PathCurve* curve = self->sneakCurve->curve;
            ApproachValueWithRamp(self->sneakCurvePos, curve->lengths[curve->count - 1] - CURVE_EDGE_INSET,
                                  g_gameClock.dt, &ramp, &hi);
            limitedSpeed = ClampBetween(sideSpeed, lo, hi);
        } else {
            limitedSpeed = sideSpeed;
        }
        // The drive in the player's frame. Moving picks the sneak sub-state and, sneaking forward,
        // the camera phase by the way it moves; still, a push at an open end picks an end sub-state
        // (CONTEXT_END_LEFT or END_RIGHT by the side the end is on).
        Vu0::Vec sideScale = Vu0::Vec::FromFloat(limitedSpeed);
        Vu0::Q(sideStep) = Vu0::MulX(Vu0::Q(sideDir), sideScale.q);
        u128 vel = Vu0::Q(approach);
        u128 localVel = Vu0::RotateTransposed(self->headingMatrix, Vu0::Add(vel, Vu0::Q(sideStep)));
        Vu0::Q(scale) = sideScale.q;
        Vu0::Vec flip = Vu0::Vec::FromFloat(-1.0f);
        u128 drive = Vu0::MulX(localVel, flip.q);
        Vu0::Q(scale) = flip.q;
        Vu0::V(self->headingVelocity) = Vu0::V(drive);
        if (g_sneakMoveSpeed < Vu0::ToFloat(Vu0::Length(drive))) {
            subState = PLAYER_SUBSTATE_CONTEXT_SNEAK;
            if (self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
                if (Vu0::ToFloat(Vu0::Length(vel)) > SNEAK_FAST_SPEED) {
                    SetPlayerSneakPhase(self, SNEAK_PHASE_CLOSING_IN);
                } else if (self->headingVelocity.y > SNEAK_DRIFT_SPEED) {
                    SetPlayerSneakPhase(self, SNEAK_PHASE_RIGHT);
                } else if (self->headingVelocity.y < -SNEAK_DRIFT_SPEED) {
                    SetPlayerSneakPhase(self, SNEAK_PHASE_LEFT);
                }
            }
        } else {
            subState = PLAYER_SUBSTATE_CONTEXT_IDLE;
            if (sideSpeed < -g_sneakMoveSpeed && (self->sneakCurve->openEnds & SNEAK_CURVE_OPEN_START)) {
                subState = self->contextMode == PLAYER_CONTEXT_MODE_SNEAK
                    ? PLAYER_SUBSTATE_CONTEXT_END_RIGHT : PLAYER_SUBSTATE_CONTEXT_END_LEFT;
            } else if (g_sneakMoveSpeed < sideSpeed && (self->sneakCurve->openEnds & SNEAK_CURVE_OPEN_END)) {
                subState = self->contextMode == PLAYER_CONTEXT_MODE_SNEAK
                    ? PLAYER_SUBSTATE_CONTEXT_END_LEFT : PLAYER_SUBSTATE_CONTEXT_END_RIGHT;
            }
            if (self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
                SetPlayerSneakPhase(self, SNEAK_PHASE_STILL);
            }
        }
        self->heading = heading;
        // Entering goes on until the player faces the heading.
        if (self->subState == PLAYER_SUBSTATE_CONTEXT_ENTER) {
            f32 turnRemaining = fabsf(WrapAngle(ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x) - self->heading));
            if (g_contextEnterTurnLimit < turnRemaining) {
                subState = PLAYER_SUBSTATE_CONTEXT_ENTER;
            }
        }
        break;
    }
    case PLAYER_CONTEXT_MODE_BARREL:
        if (self->subState == PLAYER_SUBSTATE_CONTEXT_IDLE || self->subState == PLAYER_SUBSTATE_CONTEXT_MOVE) {
            if (self->stickLevel > 0.0f) {
                subState = PLAYER_SUBSTATE_CONTEXT_MOVE;
                SetGaitBlendFromStick(self->stickHeading, self->stickLevel, self, self->barrelClips, self->barrelBlend);
            } else {
                Vu0::Q(self->headingVelocity) = Vu0::Zero();
                subState = PLAYER_SUBSTATE_CONTEXT_IDLE;
            }
        }
        break;
    case PLAYER_CONTEXT_MODE_INVISIBLE:
        if (GetUsableVaultRewards() & VAULT_REWARD_INVISIBLE_MOVE) {
            if (self->stickLevel > 0.0f) {
                subState = PLAYER_SUBSTATE_CONTEXT_MOVE;
                SetGaitBlendFromStick(self->stickHeading, self->stickLevel * g_invisibleMoveStickScale, self,
                                      self->runClips, self->runBlend);
            } else {
                Vu0::Q(self->headingVelocity) = Vu0::Zero();
                subState = PLAYER_SUBSTATE_CONTEXT_IDLE;
            }
        } else {
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            subState = PLAYER_SUBSTATE_CONTEXT_IDLE;
        }
        break;
    case PLAYER_CONTEXT_MODE_SPIRE:
        self->heading = self->stickHeading;
        Vu0::Q(self->headingVelocity) = Vu0::Zero();
        break;
    case PLAYER_CONTEXT_MODE_RAIL: {
        Vec4 localPos;
        Vec4 localNearest;
        Vec4 localDir;
        Vec4 railPos;
        Vec4 railDir;
        Vec4 steerDir;
        Vec4 stickDir;
        // The rail's point and direction nearest the player; a sliding rail drops the player off
        // its ends.
        Rail* rail = self->rail;
        PlacedObject* frame = rail->parent;
        PathCurve* curve = rail->curve;
        TransformPointBetweenFrames(NULL, frame, self->probeVertex, &localPos);
        if (curve->vt->findNearestNearTime) {
            curve->vt->findNearestNearTime(curve, &localPos, self->railTime, NULL, &localNearest, &localDir,
                                           &self->railTime, &self->railDistance);
        }
        TransformPointBetweenFrames(frame, NULL, &localNearest, &railPos);
        TransformDirectionBetweenFrames(frame, NULL, &localDir, &railDir);
        if (rail->slides != 0 && curve->wrap == 0) {
            if (self->railTime <= 0.0f || curve->times[curve->count - 1] <= self->railTime) {
                state = PLAYER_STATE_AIR;
                subState = PLAYER_SUBSTATE_FALL;
                break;
            }
        }
        // The way to walk: the stick along the rail's direction, or along its steering guide's when it
        // has one.
        railDir.z = 0.0f;
        *(Vu0::Vec*)&railDir = NormalizeOrElse(Vu0::Vec::Of(railDir), Vu0::Vec::Of(g_unitXVector));
        f32 angle = ArctangentOfRatio(railDir.y, railDir.x);
        ComputePolarOffset(&stickDir, self->stickHeading, 1.0f, 0.0f);
        if (!rail->steerGuide) {
            steerDir = railDir;
        } else {
            Vec4 guideProbe;
            Vec4 guideDir;
            PlacedObject* guideFrame = rail->steerGuide->parent;
            TransformPointBetweenFrames(NULL, guideFrame, self->probeVertex, &guideProbe);
            PathCurve* guideCurve = rail->steerGuide->curve;
            if (guideCurve->vt->findNearestPoint) {
                guideCurve->vt->findNearestPoint(guideCurve, &guideProbe, NULL, NULL, &guideDir, NULL, NULL);
            }
            TransformDirectionBetweenFrames(guideFrame, NULL, &guideDir, &steerDir);
        }
        steerDir.z = 0.0f;
        *(Vu0::Vec*)&steerDir = NormalizeOrElse(Vu0::Vec::Of(steerDir), Vu0::Vec::Of(g_unitXVector));
        f32 along = Vu0::ToFloat(Vu0::Dot(Vu0::Q(stickDir), Vu0::Q(steerDir)));
        // A way once picked holds until the stick lets go; a fresh push picks the way it leans.
        switch (self->pathStickSide) {
        case PATH_STICK_FORWARD:
            if (self->stickLevel < PATH_STICK_RELEASE) {
                self->pathStickSide = PATH_STICK_NONE;
            } else if (along < -PATH_STICK_REVERSE) {
                self->pathStickSide = PATH_STICK_BACKWARD;
            }
            break;
        case PATH_STICK_BACKWARD:
            if (self->stickLevel < PATH_STICK_RELEASE) {
                self->pathStickSide = PATH_STICK_NONE;
            } else if (along > PATH_STICK_REVERSE) {
                self->pathStickSide = PATH_STICK_FORWARD;
            }
            break;
        case PATH_STICK_NONE:
            if (pad->stickMagnitude > PATH_STICK_ENGAGE) {
                if (along >= 0.0f) {
                    self->pathStickSide = PATH_STICK_FORWARD;
                } else {
                    self->pathStickSide = PATH_STICK_BACKWARD;
                }
            }
            break;
        }
        switch (self->pathStickSide) {
        case PATH_STICK_FORWARD:
            self->railReversed = 0;
            break;
        case PATH_STICK_BACKWARD:
            self->railReversed = 1;
            break;
        }
        // How fast to walk: by the stick, short of the rail's ends, and not at all on one he slides along.
        if (rail->slides != 0) {
            along = 0.0f;
        } else {
            RampProfileHead edgeRamp;
            f32 end;
            edgeRamp.endSpeed = -self->railClips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_SLOW)].velocity.x;
            edgeRamp.maxSpeed = -self->railClips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_FAST)].velocity.x;
            edgeRamp.rampTime = g_railEdgeRampTime;
            if (curve->wrap != 0) {
                end = edgeRamp.maxSpeed;
            } else if (self->railReversed != 0) {
                ApproachValueWithRamp(self->railDistance, g_railEdgeInset, g_gameClock.dt, &edgeRamp, &end);
                end = -end;
            } else {
                ApproachValueWithRamp(self->railDistance, curve->vt->endLength(curve) - g_railEdgeInset,
                                      g_gameClock.dt, &edgeRamp, &end);
            }
            // The stick level that gives that speed between the end and full speeds.
            f32 levelLimit = (end - edgeRamp.endSpeed) / (edgeRamp.maxSpeed - edgeRamp.endSpeed);
            along = ClampBetween(self->stickLevel, 0.0f, levelLimit);
        }
        if (self->railReversed != 0) {
            angle = WrapAngle(angle + PI);
        }
        if (along > 0.0f) {
            subState = PLAYER_SUBSTATE_CONTEXT_MOVE;
            SetGaitBlendFromStick(angle, along, self, self->railClips, self->railBlend);
        } else {
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->heading = angle;
            subState = PLAYER_SUBSTATE_CONTEXT_IDLE;
        }
        break;
    }
    case PLAYER_CONTEXT_MODE_REACH:
        AimPlayerAtTarget(self);
        // He stands still as he reaches.
        // fall through
    default:
        Vu0::Q(self->headingVelocity) = Vu0::Zero();
        break;
    }
    SetPlayerState(self, state, subState);
}

// Moves a foot onto the rail the player stands on, at the place under its probe.
void FitPlayerFootToRail(Player* self, FootProbe* probe, StoredPoseSource* footPart)
{
    Vec4 pos;
    Vec4 localPoint;
    ColliderSpan span;
    if (probe->inReach == 0) {
        footPart->pos = g_zeroVector;
        return;
    }
    // The point of the rail under the foot: the probe's offset along it, the way the player faces.
    Rail* rail = self->rail;
    PathCurve* curve = rail->curve;
    PlacedObject* frame = rail->parent;
    f32 offset = probe->footPoint.x;
    if (self->railReversed != 0) {
        offset = -offset;
    }
    f32 limit = curve->vt->endLength(curve);
    f32 along;
    if (curve->wrap != 0) {
        along = WrapModulo(self->railDistance + offset, limit);
    } else {
        along = ClampBetween(self->railDistance + offset, *curve->lengths, limit);
    }
    if (curve->vt->sampleAtLength) {
        curve->vt->sampleAtLength(curve, along, &pos, NULL);
    }
    TransformPointBetweenFrames(frame, self, &pos, &localPoint);
    if (CollectSphereSpans(&probe->hipPoint, &probe->footPoint, &localPoint, probe->legReach, 1, &span) > 0) {
        Vu0::Q(footPart->pos) = Vu0::Sub(Vu0::Q(span.point[1]), Vu0::Q(probe->footPoint));
    }
}

// How far through its clip the player's state is, 0 to 1, led by g_phaseTimeOffset.
static inline f32 StateClipPhase(Player* self)
{
    AnimationPlayer* clipPlayer = self->stateAnimPlayer;
    return WrapModulo((clipPlayer->time + g_phaseTimeOffset * clipPlayer->speed) / clipPlayer->anim->length, 1.0f);
}

// Animates a Circle move: the blend of its gait and its footsteps, or both feet on a rail when he stands on
// one.
void UpdatePlayerContextAnimation(Player* self)
{
    switch (self->subState) {
    case PLAYER_SUBSTATE_CONTEXT_SNEAK: {
        StrafeClip* clips;
        BlendAnimation* blend;
        FootstepCues* cues;
        switch (self->contextMode) {
        case PLAYER_CONTEXT_MODE_SNEAK:
            clips = self->sneakClips;
            blend = self->sneakBlend;
            cues = &self->footstepCues[FOOTSTEP_GAIT_SNEAK];
            break;
        case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
            clips = self->sneakReversedClips;
            blend = self->sneakReversedBlend;
            cues = &self->footstepCues[FOOTSTEP_GAIT_SNEAK_REVERSED];
            break;
        case PLAYER_CONTEXT_MODE_INVISIBLE:
            clips = self->strafeClips;
            blend = self->strafeBlend;
            cues = &self->footstepCues[FOOTSTEP_GAIT_STRAFE];
            break;
        }
        UpdateStrafeBlendWeights(self, clips, blend);
        f32 phase = StateClipPhase(self);
        // With the player's own camera zone forced, keep the peak weight of the clip of the side he
        // sidles to.
        if (self->forcedCameraZone == self->ownCameraZone) {
            switch (self->sneakPhase) {
            case SNEAK_PHASE_LEFT:
            case SNEAK_PHASE_RIGHT:
                if (self->sneakPhase == SNEAK_PHASE_LEFT) {
                    self->sneakPeakWeight =
                        MaxF(self->sneakPeakWeight,
                             self->sneakClips[STRAFE_CLIP(STRAFE_SIDEWAYS, STRAFE_SIDE_LEFT)].weight);
                } else {
                    self->sneakPeakWeight =
                        MaxF(self->sneakPeakWeight,
                             self->sneakClips[STRAFE_CLIP(STRAFE_SIDEWAYS, STRAFE_SIDE_RIGHT)].weight);
                }
                break;
            }
        }
        PlayFootstepSound(self, cues, phase);
        break;
    }
    case PLAYER_SUBSTATE_CONTEXT_MOVE: {
        switch (self->contextMode) {
        case PLAYER_CONTEXT_MODE_RAIL:
            UpdateGaitBlendWeights(self, self->railClips, self->railBlend, self->stateAnimPlayer);
            break;
        case PLAYER_CONTEXT_MODE_BARREL:
            UpdateGaitBlendWeights(self, self->barrelClips, self->barrelBlend, self->stateAnimPlayer);
            break;
        case PLAYER_CONTEXT_MODE_INVISIBLE:
            UpdateGaitBlendWeights(self, self->runClips, self->runBlend, self->stateAnimPlayer);
            break;
        }
        f32 phase = StateClipPhase(self);
        PlayFootstepSound(self, &self->footstepCues[FOOTSTEP_GAIT_RUN], phase);
        break;
    }
    case PLAYER_SUBSTATE_CONTEXT_IDLE:
        if (self->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
            MeasurePlayerFootProbe(self, self->leftFootTip, self->leftAnkle, self->leftFootOffset,
                                   RAIL_FOOT_LIFT, &self->leftFootProbe);
            MeasurePlayerFootProbe(self, self->rightFootTip, self->rightAnkle, self->rightFootOffset,
                                   RAIL_FOOT_LIFT, &self->rightFootProbe);
            FitPlayerFootToRail(self, &self->leftFootProbe, self->leftFootOffset);
            FitPlayerFootToRail(self, &self->rightFootProbe, self->rightFootOffset);
        }
        break;
    }
}

// Holds the player on the spire or rail he stands on, and at the end of a rail when he walks off it.
void PinPlayerToSpireOrRail(Player* self)
{
    Vec4 pos;
    Vec4 localPoint;
    Vec4 localDir;
    Vec4 world;
    Vec4 dir;
    s32 contactAxes;
    switch (self->contextMode) {
    case PLAYER_CONTEXT_MODE_SPIRE:
        ConvertPositionToWorld(self->spire, &pos);
        AddPlayerObjectContacts(self, PLAYER_CONTACT_SPIRE, self->spire, &pos, NULL, self->probeVertex);
        break;
    case PLAYER_CONTEXT_MODE_RAIL: {
        Rail* rail = self->rail;
        PlacedObject* frame = rail->parent;
        PathCurve* curve = rail->curve;
        TransformPointBetweenFrames(NULL, frame, self->probeVertex, &pos);
        if (curve->vt->findNearestNearTime) {
            curve->vt->findNearestNearTime(curve, &pos, self->railTime, NULL, &localPoint, &localDir,
                                           &self->railTime, &self->railDistance);
        }
        TransformPointBetweenFrames(frame, NULL, &localPoint, &world);
        TransformDirectionBetweenFrames(frame, NULL, &localDir, &dir);
        contactAxes = PLAYER_CONTACT_RAIL;
        // Within g_railEdgeInset of an open end of a rail he walks, unless he moves away from the end, the
        // contact holds him where that stretch begins.
        if (self->rail->slides == 0 && curve->wrap == 0) {
            f32 along = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(self->velocity), Vu0::Q(dir)));
            f32 side = -Vu0::ToFloat(Vu0::Dot(Vu0::Rotate(self->rot, Vu0::Q(self->headingVelocity)), Vu0::Q(dir)));
            if ((along < -2.0f || side < 2.0f) && self->railDistance < curve->lengths[0] + g_railEdgeInset) {
                if (curve->vt->sampleAtLength) {
                    curve->vt->sampleAtLength(curve, curve->lengths[0] + g_railEdgeInset, &localPoint, NULL);
                }
                TransformPointBetweenFrames(frame, NULL, &localPoint, &world);
                contactAxes = PLAYER_CONTACT_RAIL_END;
            } else if (along > 2.0f || side > -2.0f) {
                f32 endLimit = curve->lengths[curve->count - 1] - g_railEdgeInset;
                if (self->railDistance > endLimit) {
                    if (curve->vt->sampleAtLength) {
                        curve->vt->sampleAtLength(curve, endLimit, &localPoint, NULL);
                    }
                    TransformPointBetweenFrames(frame, NULL, &localPoint, &world);
                    // The contact faces back along the rail at its far end.
                    Vu0::Q(dir) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(-1.0f));
                    contactAxes = PLAYER_CONTACT_RAIL_END;
                }
            }
        }
        AddPlayerObjectContacts(self, contactAxes, self->rail, &world, &dir, self->probeVertex);
        break;
    }
    }
}

// Changes the way the player sneaks (a SneakPhase) and the springs of the camera with it.
void SetPlayerSneakPhase(Player* self, s32 phase)
{
    if (phase == self->sneakPhase) {
        return;
    }
    self->sneakPhase = phase;
    self->sneakPhaseTime = g_gameClock.time;
    self->sneakPeakWeight = 0.0f;
    switch (phase) {
    case SNEAK_PHASE_STILL:
        self->cameraSpringMode = CAMERA_SPRING_SLOW;
        break;
    case SNEAK_PHASE_LEFT:
    case SNEAK_PHASE_RIGHT:
        if (self->forcedCameraZone == self->ownCameraZone) {
            self->cameraSpringMode = CAMERA_SPRING_LOOK_POINT;
        } else {
            self->cameraSpringMode = CAMERA_SPRING_NORMAL;
        }
        break;
    }
}

// Sets the player's own camera zone back to its defaults and turns it off.
void ResetPlayerCameraZone(Player* self)
{
    CameraZone* zone = self->ownCameraZone;
    zone->allowedModes = FOLLOW_CAMERA_MODE_FORWARD | FOLLOW_CAMERA_MODE_FREE;
    zone->planeCount = 0;
    zone->nodeCount = 0;
    zone->curve = NULL;
    zone->cameraSettings = g_playerCameraZoneSettings;
    zone->enterDriftEnabled = 1;
    zone->controllerPriority = PLAYER_CAMERA_ZONE_PRIORITY;
    zone->usesCylindricalFrame = 0;
    zone->updatesInAir = 0;
    zone->returnDriftEnabled = 0;
    zone->frameAngleStepLimit = 0;
    zone->railPosition = 0.0f;
    SetCameraZoneForcedState(zone, CAMERA_ZONE_STATE_OFF);
}

// Slides the player along a rail that slides him, then steers him as usual.
void StepPlayerInContext(Player* self)
{
    Vec4 dir;
    Vec4 force;
    f32 pushMax;
    f32 pushMin;
    if (self->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
        Rail* rail = self->rail;
        if (rail->slides != 0) {
            PathCurve* curve = rail->curve;
            if (curve->vt->sampleAtTime) {
                curve->vt->sampleAtTime(curve, self->railTime, NULL, &dir);
            }
            TransformDirectionBetweenFrames(rail->parent, NULL, &dir, &dir);
            // Gravity's pull along the rail, held to what keeps the speed within the limit, less
            // the part of it gravity applies already.
            f32 down = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(dir), Vu0::Q(self->gravity)));
            f32 along = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(dir), Vu0::Q(self->velocity)));
            ApproachValueWithRamp(along, rail->slideSpeedLimit, g_gameClock.dt, &g_railSlideSpeedRamp, &pushMax);
            ApproachValueWithRamp(along, -rail->slideSpeedLimit, g_gameClock.dt, &g_railSlideSpeedRamp, &pushMin);
            f32 push = ClampBetween(rail->slideGravityScale * down, pushMin, pushMax);
            Vu0::Q(force) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(push - down));
            AddColliderForce(self, &force);
        }
    }
    ApplyPlayerDefaultSteering(self);
}

// Whether no guard squad is searching or alerted.
s32 AreGuardSquadsCalm(Player* self)
{
    void* squads[MAX_GUARD_SQUADS];
    s32 count = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_GUARD_SQUAD, NULL, MAX_GUARD_SQUADS, squads);
    for (s32 i = 0; i < count; i++) {
        GuardSquad* squad = (GuardSquad*)squads[i];
        switch (squad->state) {
        case GUARD_SQUAD_STATE_SEARCHING:
        case GUARD_SQUAD_STATE_ALERTED:
            return 0;
        }
    }
    return 1;
}
