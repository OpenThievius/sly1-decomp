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
struct ObjectPlacementScore { u8 vecA[0x10]; u8 vecB[0x10]; f32 result; };
struct PointPlacementScore { u8 vecA[0x10]; f32 result; };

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
void SetPlayerOnOffPhase(Player* self, s32 n);

// The file's .data, in retail's order.
float g_targetSearchLimit = 150.0f;
float g_targetPathEdgeInset = 50.0f;
float g_targetReach = 250.0f;
float g_farTargetDistance = 1000.0f;
float g_targetCostWeight = 1.25f;
float D_00274E14 = 2.0f;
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

// Chooses the Circle move: the nearest of the target curves, points, parts, grab objects and target
// vectors (and the vault once every clue bottle is found), or target if given; with nothing near,
// invisibility when Sly has it. It sets the matching target fields and aim mode, gives the
// sub-state to enter (PLAYER_SUBSTATE_CONTEXT_ENTER or CONTEXT_IDLE) and the PlayerContextMode in
// *out; -1 when there is no move.
s32 ChooseNearbyPlayerTarget(Player* self, void* target, s32* contextMode)
{
    Vec4 localPos;
    Vec4 nearest;
    f32 curveT;
    f32 vectorT;
    s32 kind = -1;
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

    for (TargetCurve* candidateCurve = (TargetCurve*)g_targetCurveList.head; candidateCurve != 0; candidateCurve = *(TargetCurve**)&candidateCurve->link) {
        TransformPointBetweenFrames(0, (PlacedObject*)candidateCurve->parent, &self->worldPos, &localPos);
        PathCurve* s = candidateCurve->curve;
        if (s->vt->findNearestPoint != 0) {
            s->vt->findNearestPoint(s, &localPos, 0, &nearest, 0, 0, &curveT);
        }
        f32 d = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(localPos), Vu0::Q(nearest))));
        if (d < best || candidateCurve == target) {
            curveU = curveT;
            best = best <? d;
            curve = candidateCurve;
            kind = 0;
        }
    }
    for (TargetPoint* candidatePoint = (TargetPoint*)g_targetPointList.head; candidatePoint != 0; candidatePoint = *(TargetPoint**)&candidatePoint->link) {
        ConvertPositionToWorld(candidatePoint, &localPos);
        dist = Vu0::Distance(localPos, self->worldPos);
        dist = __builtin_fabsf(dist - candidatePoint->circleRadius);
        if (dist < best || candidatePoint == target) {
            best = best <? dist;
            point = candidatePoint;
            kind = 1;
        }
    }
    for (ListedCollisionPart* candidatePart = (ListedCollisionPart*)g_partList.head; candidatePart != 0; candidatePart = *(ListedCollisionPart**)&candidatePart->listLink) {
        dist = Vu0::Distance(candidatePart->worldPos, self->worldPos);
        dist = __builtin_fabsf(dist - candidatePart->ringRadius);
        if (dist < best || candidatePart == target) {
            part = candidatePart;
            best = best <? dist;
            kind = 2;
        }
    }
    for (AimSpot* spot = (AimSpot*)g_aimSpotList.list.head; spot != 0; spot = *(AimSpot**)&spot->link) {
        if (spot != self->previousBoundObject && (spot->attackMask & ATTACK_KIND_HOOK) && (target == 0 || spot == target) && IsObjectOfKind(spot, 0x76) != 0) {
            GetObjectWorldPosition(spot, &localPos);
            f32 d = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(localPos), Vu0::Q(self->worldPos)))) - g_targetReach;
            if (d < (best <? 0.0f) || spot == target) {
                best = best <? d;
                hookSpot = (HookSpot*)spot;
                kind = 6;
            }
        }
    }
    for (TargetVector* candidateVector = (TargetVector*)g_targetVectors.list.head; candidateVector != 0; candidateVector = *(TargetVector**)&candidateVector->link) {
        TransformPointBetweenFrames(0, (PlacedObject*)candidateVector->parent, &self->worldPos, &localPos);
        PathCurve* s = candidateVector->curve;
        if (s->vt->findNearestPoint != 0) {
            s->vt->findNearestPoint(s, &localPos, 0, &nearest, 0, 0, &vectorT);
        }
        TransformPointBetweenFrames((PlacedObject*)candidateVector->parent, 0, &nearest, &nearest);
        f32 d = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(nearest), Vu0::Q(self->worldPos)))) - g_targetReach;
        if (d < (best <? 0.0f) || candidateVector == target) {
            d = best <? d;
            vectorU = vectorT;
            vector = candidateVector;
            best = d;
            kind = 7;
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
            kind = 5;
            targetVault = self->world->vault;
        }
    }
    s32 substate;
    switch (kind) {
    case 0:
        *contextMode = curve->sneakMode;
        substate = PLAYER_SUBSTATE_CONTEXT_ENTER;
        self->targetCurve = curve;
        self->targetCurvePos = curveU;
        break;
    case 1:
        *contextMode = point->sneakMode;
        substate = PLAYER_SUBSTATE_CONTEXT_ENTER;
        self->targetPoint = point;
        break;
    case 2:
        *contextMode = PLAYER_CONTEXT_MODE_SNEAK_REVERSED;
        substate = PLAYER_SUBSTATE_CONTEXT_ENTER;
        self->heldObject = part;
        break;
    case 6:
        self->boundObject = hookSpot;
        self->aimTarget = hookSpot;
        self->aimCurve = 0;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        *contextMode = PLAYER_CONTEXT_MODE_REACH;
        substate = PLAYER_SUBSTATE_CONTEXT_IDLE;
        break;
    case 7:
        self->aimCurve = vector;
        self->aimCurvePos = vectorU;
        self->boundObject = 0;
        self->aimTarget = 0;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        *contextMode = PLAYER_CONTEXT_MODE_REACH;
        substate = PLAYER_SUBSTATE_CONTEXT_IDLE;
        break;
    case 5:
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

// Scores landing on a moving target: when the player can reach the point's height, it builds a
// Hermite arc from the player to the point and the cost is the arc's horizontal length (at most
// 1000000); when it cannot, the time is the fall time and the cost 1010000 less the height reached.
// Also gives the end point and velocity.
void ScorePlayerTargetPlacement(Player* self, Vec4* point, BaseObject* frame, Vec4* start, Vec4* extra, f32* outTime, f32* outCost, Vec4* outPoint, Vec4* outVel)
{
    Vec4 vel;
    Vec4 reach;
    Vec4 seg1;
    Vec4 seg2;
    Vec4 weight;
    f32 t;
    // Out of reach: the cost grows with how far short of the point's height the fall ends.
    ComputeObjectMotionInFrame((PlacedObject*)frame, 0, start, &vel, 0, 0, 0);
    if (SolveArrivalTimeAtHeight(self, (Vec4*)self->probeVertex, point, start, &vel, &t) == 0) {
        f32 dz = point->z - vel.z;
        f32 g = self->gravity.z;
        f32 fall = -dz / g;
        f32 tt = fall >? 0.0f;
        f32 h = ((Vec4*)self->probeVertex)->z - start->z + (g * (tt * 0.5f) * tt + dz * tt);
        if (outTime != 0) {
            *outTime = tt;
        }
        if (outCost != 0) {
            *outCost = 1010000.0f - h;
        }
        return;
    }
    // In reach: where the point will be (led by at most 0.15 s of its motion), and the arc's length
    // as the cost.
    Vu0::Set(weight, Vu0::FromFloat(MinF(t, 0.15f)));
    Vu0::Set(reach, Vu0::MulAddX(Vu0::Q(*start), Vu0::Q(vel), Vu0::Q(weight)));
    if (extra != 0) {
        *(Vu0::Vec*)&vel = Vu0::Add(Vu0::Vec::Of(vel), Vu0::Vec::Of(*extra));
    }
    if (outTime != 0) {
        *outTime = t;
    }
    if (outCost != 0) {
        EvaluateHermiteVectorSegment(t, 0.0f, 1.0f, (const Vec4*)self->probeVertex, point, &reach, &vel, 0, 0, &seg1);
        f32 a = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(seg1), Vu0::Q(seg1))));
        EvaluateHermiteVectorSegment(t, t, 1.0f, (const Vec4*)self->probeVertex, point, &reach, &vel, 0, 0, &seg2);
        f32 b = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(seg2), Vu0::Q(seg2))));
        *outCost = ((a + b) * (t * 0.5f)) <? 1000000.0f;
    }
    if (outPoint != 0) {
        *outPoint = reach;
    }
    if (outVel != 0) {
        *outVel = vel;
    }
}

// The definition's parameters in the order the call below writes them: retail's caller
// evaluates its float arguments there, and only their place in the list decides that.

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

// Works out where the player is put on a class 0x71 object at place t: the point (in outA, in the
// world) and the offset along its curve's direction in outB, which follows the stick (its heading
// and length) projected on the direction and is clamped by two ramps that start at the curve's two
// ends.
void PlaceOnRail(Player* self, Rail* node, Vec4* outA, Vec4* outB, f32 t)
{
    Vec4 a;
    Vec4 b;
    Vec4 c;
    Vec4 d;
    Vec4 e;
    Vec4 f;
    f32 lo;
    f32 hi;
    PathCurve* curve = node->curve;
    // The rail's point and direction at t, in the world.
    if (curve->vt->sampleAtTime != 0) {
        curve->vt->sampleAtTime(curve, t, &a, &b);
    }
    TransformPointBetweenFrames((PlacedObject*)node->parent, 0, &a, &c);
    TransformDirectionBetweenFrames((PlacedObject*)node->parent, 0, &b, &d);
    // The stick's push along the rail, kept to what the walk can stop in before either end.
    ComputePolarOffset((Vec3*)&e, self->stickHeading, Vu0::ToFloat(Vu0::Length(Vu0::Q(self->railItems[1].velocity))) * self->stickLevel, 0.0f);
    f32 along = Vu0::ToFloat(Vu0::Dot(Vu0::Q(e), Vu0::Q(d)));
    PathCurve* lengthCurve = node->curve;
    f32 value = lengthCurve->vt->lengthAtTime(lengthCurve, t);
    f.y = -self->railItems[0].velocity.x;
    f.x = -self->railItems[1].velocity.x;
    f.z = g_pathEdgeRampTime;
    ApproachValueWithRamp(value, g_targetPathEdgeInset, g_gameClock.dt, (RampProfile*)&f, &lo);
    PathCurve* endCurve = node->curve;
    ApproachValueWithRamp(value, endCurve->vt->endLength(endCurve) - g_targetPathEdgeInset, g_gameClock.dt, (RampProfile*)&f, &hi);
    *outA = c;
    f32 clamped = ClampBetween(along, lo, hi);
    Vu0::Q(*outB) = Vu0::MulX(Vu0::Q(d), Vu0::Scalar(clamped));
}

// The score of landing on a target object at parameter t: places the point on the object and
// rates it for the player (ScorePlayerTargetPlacement).
f32 ScoreRailAt(TargetCostContext* self, f32 t)
{
    ObjectPlacementScore score;
    PlaceOnRail(self->player, (Rail*)self->target, (Vec4*)score.vecA, (Vec4*)score.vecB, t);
    ScorePlayerTargetPlacement(self->player, &self->point, self->target->parent, (Vec4*)score.vecA, (Vec4*)score.vecB, 0, &score.result, 0, 0);
    return score.result;
}

// Same as ScoreRailAt for a target point at parameter t.
f32 ScoreTargetPointAt(TargetCostContext* self, f32 t)
{
    PointPlacementScore score;
    PlaceOnTargetPoint((TargetPoint*)self->target, (Vec4*)score.vecA, 0, t);
    ScorePlayerTargetPlacement(self->player, &self->point, self->target->parent, (Vec4*)score.vecA, 0, 0, &score.result, 0, 0);
    return score.result;
}

// Same as ScoreRailAt for a target curve at parameter t.
f32 ScoreTargetCurveAt(TargetCostContext* self, f32 t)
{
    PointPlacementScore score;
    PlaceOnTargetCurve((TargetCurve*)self->target, (Vec4*)score.vecA, 0, t);
    ScorePlayerTargetPlacement(self->player, &self->point, self->target->parent, (Vec4*)score.vecA, 0, 0, &score.result, 0, 0);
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
// too far above or below it is the height plus 1010000, otherwise it follows the sideways
// acceleration that closes the gap. It also gives the leap's end point and velocity.
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
void ScorePlayerLeapToPoint(Player* self, BaseObject* frame, f32 t, Vec4* point, f32* outCost, Vec4* outPoint, Vec4* outVel)
{
    Vec4 pos0;
    Vec4 p;
    Vec4 d;
    Vec4 acc;
    Vec4 vel;
    // Where the player's fall puts it at t, and where the point will be then.
    Vu0::Set(pos0, Vu0::MulAddX2(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(t), Vu0::Q(self->gravity), Vu0::Scalar(t * (t * 0.5f))));
    p = *point;
    TransformPointAtTime((PlacedObject*)frame, 0, t, &p, 0, 0, 0);
    Vu0::Set(d, Vu0::Sub(Vu0::Q(p), Vu0::Q(pos0)));
    f32 reach = g_targetReach;
    f32 dist2 = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(d), Vu0::Q(d)));
    if (dist2 < reach * reach) {
        if (outCost != 0) {
            *outCost = Fpu::Sqrt(dist2) - reach;
        }
        if (outPoint != 0) {
            *outPoint = pos0;
        }
        if (outVel != 0) {
            Vu0::Q(*outVel) = Vu0::MulAddX(Vu0::Q(self->velocity), Vu0::Q(self->gravity), Vu0::Scalar(t));
        }
        return;
    }
    // Too far above or below to reach.
    f32 az = __builtin_fabsf(d.z);
    if (reach < az || t == 0.0f) {
        if (outCost != 0) {
            *outCost = az + 1010000.0f;
        }
        if (outPoint != 0) {
            *outPoint = pos0;
        }
        if (outVel != 0) {
            Vu0::Q(*outVel) = Vu0::MulAddX(Vu0::Q(self->velocity), Vu0::Q(self->gravity), Vu0::Scalar(t));
        }
        return;
    }
    // Otherwise the sideways acceleration that closes the gap over t, and a cost by that speed.
    d.z = 0.0f;
    f32 l = NormalizeVector(d, g_zeroVector);
    f32 gap = l - Fpu::Sqrt(g_targetReach * g_targetReach - az * az);
    Vu0::Set(acc, Vu0::MulX(Vu0::Q(d), Vu0::Scalar((gap + gap) / (t * t))));
    Vu0::Set(vel, Vu0::MulAddX2(Vu0::Q(self->velocity), Vu0::Q(self->gravity), Vu0::Scalar(t), Vu0::Q(acc), Vu0::Scalar(t)));
    if (outCost != 0) {
        *outCost = ((D_00274E14 + D_00274E14) * gap / t) <? 1000000.0f;
    }
    if (outPoint != 0) {
        Vu0::Q(*outPoint) = Vu0::MulAddX(Vu0::Q(pos0), Vu0::Q(acc), Vu0::Scalar(t * (t * 0.5f)));
    }
    if (outVel != 0) {
        Vu0::Q(*outVel) = Vu0::MulAddX2(Vu0::Q(self->velocity), Vu0::Q(self->gravity), Vu0::Scalar(t), Vu0::Q(acc), Vu0::Scalar(t));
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
    f32 quarter = 0.25f;
    frame.args.self = self->self;
    frame.args.frame = vector->parent;
    frame.args.point = frame.point;

    FindLocalMinimum((MinimumFn)ScoreTargetPathAt, &frame.args, 0.5f, quarter, quarter, 3.0f, 0, &frame.score);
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
    // Walk the arc in 0.1 s steps; a hit more than 100 from its end stops the walk.
    f32 t = 0.0f;
    for (;;) {
        EvaluateHermiteVectorSegment(duration, t, 1.0f, (const Vec4*)start, (const Vec4*)startVel, end, (const Vec4*)endVel, &arcPoint, 0, 0);
        if (t != 0.0f) {
            if (FindNearestSpanObject(0, &prevPoint, &arcPoint, count, list, (ColliderSpan*)&hit) != 0) {
                if (100.0f < Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(hit.point), Vu0::Q(*end))))) {
                    break;
                }
            }
        }
        prevPoint = arcPoint;
        if (t == duration) {
            break;
        }
        t = duration <? (t + 0.1f);
    }
    // The line on to the point after the arc must be clear too.
    if (afterPoint != 0) {
        if (FindNearestSpanObject(0, &prevPoint, afterPoint, count, list, (ColliderSpan*)&hit) != 0) {
            if (hit.exitTime != 1.0f) {
                if (50.0f < Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(hit.point), Vu0::Q(*afterPoint))))) {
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
    Vec4 cur0;
    Vec4 best0;
    Vec4 cur1;
    Vec4 best1;
    Vec4 from;
    Vec4 at;
    f32 t;
    f32 cost;
    f32 tPath;
    f32 tPathBest;
    f32 tVector;
    f32 tVectorBest;
    f32 tPoint;
    f32 tCurve;
    f32 tCurveBest;
    s32 kind = -1;
    ListedPointObject* bestSpire;
    Rail* bestRail;
    TargetPoint* bestPoint;
    TargetCurve* bestCurve;
    HookSpot* bestHook;
    TargetVector* bestClimb;
    f32 bestCost;
    f32 bestT;
    f32 bestPathT;
    f32 bestPointT;
    f32 bestCurveT;
    f32 bestVectorT;

    // With a target to keep, every other candidate is skipped and the kept one wins whatever it
    // costs.
    if (keep != 0) {
        bestCost = -3.40282347e+38f;
    } else {
        bestCost = 3.40282347e+38f;
    }
    bestT = 0.0f;
    // Spires: the leap's cost to each one not too far below; each kind of target below is scored
    // the same way, given its own bias, and dropped over the cost limit or when the arc is blocked.
    ComputeUpwardBoostVelocity(self, &from);
    for (ListedPointObject* candidate = (ListedPointObject*)self->world->listedPoints.head; candidate != 0; candidate = *(ListedPointObject**)&candidate->link) {
        ConvertPositionToWorld(candidate, &at);
        if (candidate != keep && candidate->maxHeightAbove < self->pos.z - at.z) {
            continue;
        }
        ScorePlayerTargetPlacement(self, &from, candidate->parent, &at, 0, &t, &cost, &cur0, &cur1);
        cur1.z = from.z + t * self->gravity.z;
        if (candidate != keep) {
            if (cost >= g_targetMaxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, candidate, cost, g_placementTargetBias);
            if (bestCost <= cost) {
                continue;
            }
            if (AddTargetObstructionCost(t, self, 0, 0, (void*)self->probeVertex, &from, &cur0, &cur1, 0)) {
                continue;
            }
        }
        best0 = cur0;
        best1 = cur1;
        bestSpire = candidate;
        kind = 3;
        bestCost = bestCost <? cost;
        bestT = t;
    }
    // Rails: the cheapest place along each rail, searched from the point nearest the player and
    // kept clear of the ends.
    for (Rail* path = (Rail*)self->world->rails.head; path != 0; path = *(Rail**)&path->link) {
        Vec4 at2;
        CostContext ctx;
        Vec4 railOffset;
        TransformPointBetweenFrames(0, (PlacedObject*)path->parent, (Vec4*)self->probeVertex, &at);
        if (path->curve->vt->findNearestPoint) {
            path->curve->vt->findNearestPoint(path->curve, &at, 0, &at2, 0, &tPath, 0);
        }
        TransformPointBetweenFrames((PlacedObject*)path->parent, 0, &at2, &at2);
        if (path != keep && path->maxHeightAbove < self->pos.z - at2.z) {
            continue;
        }
        ctx.self = self;
        ctx.target = path;
        ctx.v = from;
        CostContext* c = &ctx;
        f32 start = tPath;
        f32 step = GetPathCurveSearchStep(path->curve);
        f32 lo = path->curve->vt->timeAtLength(path->curve, g_targetPathEdgeInset);
        FindLocalMinimum((MinimumFn)ScoreRailAt, c, start, step, lo,
                         path->curve->vt->timeAtLength(path->curve, path->curve->vt->endLength(path->curve) - g_targetPathEdgeInset),
                         &tPathBest, &cost);
        if (path != keep) {
            if (cost >= g_targetMaxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, path, cost, g_railTargetBias);
            if (bestCost <= cost) {
                continue;
            }
        }
        PlaceOnRail(self, path, &at2, &railOffset, tPathBest);
        ScorePlayerTargetPlacement(self, &from, path->parent, &at2, &railOffset, &t, 0, &cur0, &cur1);
        cur1.z = from.z + t * self->gravity.z;
        if (path != keep && AddTargetObstructionCost(t, self, 0, 0, (void*)self->probeVertex, &from, &cur0, &cur1, 0)) {
            continue;
        }
        best0 = cur0;
        best1 = cur1;
        bestRail = path;
        kind = 4;
        bestCost = bestCost <? cost;
        bestT = t;
        bestPathT = tPathBest;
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
            if (!IsObjectOfKind(candidate, 0x76)) {
                continue;
            }
        }
        GetObjectWorldPosition(candidate, &at);
        if (candidate != keep) {
            if (((HookSpot*)candidate)->maxHeightAbove < self->pos.z - at.z) {
                continue;
            }
            s32 far = g_farTargetDistance * g_farTargetDistance < DistanceSquared(at, self->worldPos);
            if (far) {
                continue;
            }
        }
        PathScoreArgs args;
        Vec4 p;
        args.self = self;
        args.frame = candidate->parent;
        args.point = candidate->pos;
        FindLocalMinimum((MinimumFn)ScoreTargetPathAt, &args, 0.5f, 0.25f, 0.25f, 3.0f, &t, &cost);
        ScorePlayerLeapToPoint(self, args.frame, t, &args.point, 0, &cur0, &cur1);
        if (candidate != keep) {
            if (cost >= g_targetMaxCost) {
                continue;
            }
            cost = AddRepeatTargetPenalty(self, candidate, cost, g_hookTargetBias);
            if (bestCost <= cost) {
                continue;
            }
            TransformPointBetweenFrames((PlacedObject*)args.frame, 0, &args.point, &p);
            if (AddTargetObstructionCost(t, self, 0, 0, &self->worldPos, &self->velocity, &cur0, &cur1, &p)) {
                continue;
            }
        }
        best0 = cur0;
        best1 = cur1;
        best0.z -= 75.0f;
        bestHook = (HookSpot*)candidate;
        kind = 6;
        bestCost = cost <? bestCost;
        bestT = t;
    }
    // Climbing paths: the cheapest place along each one, then the leap's time to it.
    for (TargetVector* candidate = (TargetVector*)g_targetVectors.list.head; candidate != 0; candidate = *(TargetVector**)&candidate->link) {
        Vec4 at2;
        PathScoreContext near;
        PathScoreArgs args;
        Vec4 p;
        TransformPointBetweenFrames(0, (PlacedObject*)candidate->parent, &self->worldPos, &at);
        if (candidate->curve->vt->findNearestPoint) {
            candidate->curve->vt->findNearestPoint(candidate->curve, &at, 0, &at2, 0, 0, &tVector);
        }
        TransformPointBetweenFrames((PlacedObject*)candidate->parent, 0, &at2, &at2);
        if (candidate != keep) {
            if (candidate->maxHeightAbove < self->pos.z - at2.z) {
                continue;
            }
            s32 far = g_farTargetDistance < Distance(at2, self->worldPos);
            if (far) {
                continue;
            }
        }
        PathScoreContext* n = &near;
        near.self = self;
        near.target = candidate;
        f32 start = tVector;
        FindLocalMinimum((MinimumFn)ScoreTargetPathNearest, n, start, 100.0f, 50.0f, candidate->curve->vt->endLength(candidate->curve) - 50.0f,
                         &tVectorBest, &cost);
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
            candidate->curve->vt->sampleAtLength(candidate->curve, tVectorBest, &args.point, 0);
        }
        FindLocalMinimum((MinimumFn)ScoreTargetPathAt, &args, 0.5f, 0.25f, 0.25f, 3.0f, &t, 0);
        ScorePlayerLeapToPoint(self, args.frame, t, &args.point, 0, &cur0, &cur1);
        if (candidate != keep) {
            TransformPointBetweenFrames((PlacedObject*)candidate->parent, 0, &args.point, &p);
            if (AddTargetObstructionCost(t, self, 0, 0, &self->worldPos, &self->velocity, &cur0, &cur1, &p)) {
                continue;
            }
        }
        best0 = cur0;
        kind = 7;
        best0.z -= 75.0f;
        best1 = cur1;
        bestClimb = candidate;
        bestCost = cost <? bestCost;
        bestT = t;
        bestVectorT = tVectorBest;
    }
    // Target points: the cheapest place round each point's circle, from the player's bearing.
    for (TargetPoint* candidate = (TargetPoint*)g_targetPointList.head; candidate != 0; candidate = *(TargetPoint**)&candidate->link) {
        CostContext ctx;
        Vec4 d;
        // The point and curve searches weigh their cost and test it against the limit, both
        // named here (bound by reference: their %hi parts are formed at the top of the body).
        const f32& weight = g_targetCostWeight;
        const f32& maxCost = g_targetMaxCost;
        ConvertPositionToWorld(candidate, &at);
        if (candidate->maxHeightAbove < self->pos.z - at.z) {
            continue;
        }
        CostContext* c = &ctx;
        void* fn = (void*)ScoreTargetPointAt;
        Vu0::Set(d, Vu0::Sub(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(at)).q);
        ctx.v = self->velocity;
        ctx.self = self;
        ctx.target = candidate;
        f32 lo = -3.40282347e+38f;
        f32 hi = 3.40282347e+38f;
        FindLocalMinimum((MinimumFn)fn, c, ArctangentOfRatio(d.y, d.x) * candidate->circleRadius, g_pointSearchStep, lo, hi, &tPoint, &cost);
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
        PlaceOnTargetPoint(candidate, &at, 0, tPoint);
        ScorePlayerTargetPlacement(self, &self->velocity, candidate->parent, &at, 0, &t, 0, &cur0, &cur1);
        cur1.z = self->velocity.z + t * self->gravity.z;
        if (candidate != keep && AddTargetObstructionCost(t, self, 0, 0, (void*)self->probeVertex, &self->velocity, &cur0, &cur1, 0)) {
            continue;
        }
        best0 = cur0;
        best1 = cur1;
        bestPoint = candidate;
        kind = 1;
        bestCost = cost <? bestCost;
        bestT = t;
        bestPointT = tPoint;
    }
    // Target curves: the cheapest place along each curve, clear of its ends.
    for (TargetCurve* candidate = (TargetCurve*)g_targetCurveList.head; candidate != 0; candidate = *(TargetCurve**)&candidate->link) {
        Vec4 at2;
        CostContext ctx;
        const f32& weight = g_targetCostWeight;
        const f32& maxCost = g_targetMaxCost;
        TransformPointBetweenFrames(0, (PlacedObject*)candidate->parent, (Vec4*)self->probeVertex, &at);
        if (candidate->curve->vt->findNearestPoint) {
            candidate->curve->vt->findNearestPoint(candidate->curve, &at, 0, &at2, 0, 0, &tCurve);
        }
        TransformPointBetweenFrames((PlacedObject*)candidate->parent, 0, &at2, &at2);
        if (candidate->maxHeightAbove < self->pos.z - at2.z) {
            continue;
        }
        CostContext* c = &ctx;
        ctx.self = self;
        ctx.v = self->velocity;
        ctx.target = candidate;
        f32 start = tCurve;
        FindLocalMinimum((MinimumFn)ScoreTargetCurveAt, c, start, g_curveSearchStep, 30.0f, candidate->curve->vt->endLength(candidate->curve) - 30.0f,
                         &tCurveBest, &cost);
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
        PlaceOnTargetCurve(candidate, &at2, 0, tCurveBest);
        ScorePlayerTargetPlacement(self, &self->velocity, candidate->parent, &at2, 0, &t, 0, &cur0, &cur1);
        cur1.z = self->velocity.z + t * self->gravity.z;
        if (candidate != keep && AddTargetObstructionCost(t, self, 0, 0, (void*)self->probeVertex, &self->velocity, &cur0, &cur1, 0)) {
            continue;
        }
        bestCost = cost <? bestCost;
        best0 = cur0;
        best1 = cur1;
        bestCurve = candidate;
        kind = 0;
        bestT = t;
        bestCurveT = tCurveBest;
    }
    // After a failed code checksum, the leap fails at random once the game has run 30 to 120 s.
    if (g_codeChecksumFailed != 0 && g_gameClock.time > RandomFloatInRange(30.0f, 120.0f)) {
        return self->subState;
    }
    s32 state;
    // Take the winner as the player's target, or play the failure sound and stay.
    switch (kind) {
    case 3:
        self->targetNode = bestSpire;
        state = PLAYER_SUBSTATE_LEAP_TO_SPIRE;
        break;
    case 4:
        self->targetTrack = bestRail;
        self->trackPos = bestPathT;
        self->trackDistance = bestRail->curve->vt->lengthAtTime(bestRail->curve, bestPathT);
        state = PLAYER_SUBSTATE_LEAP_TO_RAIL;
        break;
    case 1:
        self->targetPoint = bestPoint;
        self->targetPointPlace = bestPointT;
        state = PLAYER_SUBSTATE_LEAP_TO_POINT;
        break;
    case 0:
        self->targetCurve = bestCurve;
        self->targetCurvePos = bestCurveT;
        state = PLAYER_SUBSTATE_LEAP_TO_CURVE;
        break;
    case 6:
        self->aimCurve = 0;
        self->boundObject = bestHook;
        self->aimTarget = bestHook;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        state = PLAYER_SUBSTATE_LEAP_TO_HOOK;
        break;
    case 7:
        self->aimCurve = bestClimb;
        self->aimCurvePos = bestVectorT;
        self->boundObject = 0;
        self->aimTarget = 0;
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_REACH);
        UpdatePlayerAimTarget(self);
        state = PLAYER_SUBSTATE_LEAP_TO_CLIMB;
        break;
    default:
        StartSoundEffect(0x7E, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
        state = self->subState;
        break;
    }
    // Where and when the leap lands, for the player's pose.
    OwnerSnapshotAttachment* r = (OwnerSnapshotAttachment*)self->selfPoseSource;
    r->time = g_gameClock.time + bestT;
    ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos = best0;
    ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos.z += 75.0f;
    ((OwnerSnapshotAttachment*)self->selfPoseSource)->vec = best1;
    return state;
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
// SetPlayerState. The locals are the function's own and shared
// between the cases, as retail's frame shows (0x00 to 0x90, then the four floats): b and i also
// serve as ramp profiles, k as the stack slot of the scale vectors, stored after their products.
void ControlPlayerOnTarget(Player* self, PadRecord* pad)
{
    Vec4 a;
    Vec4 b;
    Vec4 c;
    Vec4 d;
    Vec4 e;
    Vec4 f;
    Vec4 k;
    Vec4 h;
    Vec4 i;
    Vec4 j;
    f32 heading;
    f32 lo;
    f32 hi;
    f32 end;
    s32 mode = self->state;
    s32 sub = self->subState;
    switch (self->contextMode) {
    case PLAYER_CONTEXT_MODE_SNEAK:
    case PLAYER_CONTEXT_MODE_SNEAK_REVERSED: {
        // The place on the target nearest the player and the heading that faces it, then ease onto
        // that place at the sneak clip's speed.
        if (self->targetCurve != 0) {
            FindTargetCurveLengthNearCollider(self->targetCurve, &self->targetCurvePos, &a, &heading);
        } else if (self->targetPoint != 0) {
            PlaceTargetPointNearCollider(self->targetPoint, &a, &heading);
        } else {
            FindRingPointTowardCollider(self->heldObject, &a, &heading);
        }
        f32 speed;
        if (self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
            speed = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->sneakSlots[4].velocity))) *
                    ((PhasePlayer*)self->stateAnimPlayer)->speed;
        } else {
            speed = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->sneakReversedSlots[2].velocity))) *
                    ((PhasePlayer*)self->stateAnimPlayer)->speed;
        }
        a.z = self->pos.z;
        b.x = speed;
        b.y = 0.0f;
        b.z = g_sneakApproachRampTime;
        ApproachPointWithRamp(Vu0::Q(self->pos), Vu0::Q(a), g_gameClock.dt, (RampProfile*)&b, &c);
        // Move sideways with the stick's part along the target (none below 0.2), within the speed
        // the easing leaves, and short of an open curve's ends.
        f32 turn;
        if (self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
            turn = heading + 1.57079637f;
        } else {
            turn = heading - 1.57079637f;
        }
        ComputePolarOffset((Vec3*)&d, turn, 1.0f, 0.0f);
        ComputePolarOffset((Vec3*)&e, self->stickHeading, 1.0f, 0.0f);
        f32 cosine = g_sneakStickGain * Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(d), Vu0::Q(e)));
        f32 side;
        side = ClampBetween(cosine, -1.0f, 1.0f);
        side = side * self->stickLevel;
        if (__builtin_fabsf(side) < 0.2f) {
            side = 0.0f;
        }
        f32 v = side * speed;
        v = Fpu::Sqrt(speed * speed - Vu0::ToFloat(Vu0::Dot(Vu0::Q(c), Vu0::Q(c)))) <? v;
        f32 t;
        if (self->targetCurve != 0 && self->targetCurve->curve->wrap == 0) {
            ApproachValueWithRamp(self->targetCurvePos, 30.0f, g_gameClock.dt, (RampProfile*)&b, &lo);
            PathCurve* m = self->targetCurve->curve;
            ApproachValueWithRamp(self->targetCurvePos, m->lengths[m->count - 1] - 30.0f, g_gameClock.dt, (RampProfile*)&b, &hi);
            t = ClampBetween(v, lo, hi);
        } else {
            t = v;
        }
        // The drive in the player's frame. Moving picks the sneak sub-state and, sneaking forward,
        // the camera phase by the way it moves; still, a push at an open end picks an end sub-state
        // (0x12, 0x13).
        Vu0::Vec s = Vu0::Vec::FromFloat(t);
        Vu0::Q(f) = Vu0::MulX(Vu0::Q(d), s.q);
        u128 vel = Vu0::Q(c);
        u128 localVel = Vu0::RotateTransposed(self->headingMatrix, Vu0::Add(vel, Vu0::Q(f)));
        *(Vu0::Vec*)&k = s;
        Vu0::Vec n = Vu0::Vec::FromFloat(-1.0f);
        u128 drive = Vu0::MulX(localVel, n.q);
        *(Vu0::Vec*)&k = n;
        *(Vu0::Vec*)&self->headingVelocity = *(Vu0::Vec*)&drive;
        if (g_driveSpeedThreshold < Vu0::ToFloat(Vu0::Length(drive))) {
            sub = PLAYER_SUBSTATE_CONTEXT_SNEAK;
            if (self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
                if (45.0f < Vu0::ToFloat(Vu0::Length(vel))) {
                    SetPlayerOnOffPhase(self, 0);
                } else if (20.0f < self->headingVelocity.y) {
                    SetPlayerOnOffPhase(self, 2);
                } else if (self->headingVelocity.y < -20.0f) {
                    SetPlayerOnOffPhase(self, 1);
                }
            }
        } else {
            sub = PLAYER_SUBSTATE_CONTEXT_IDLE;
            if (v < -g_driveSpeedThreshold && (self->targetCurve->openEnds & 1)) {
                sub = self->contextMode == PLAYER_CONTEXT_MODE_SNEAK ? 0x13 : 0x12;
            } else if (g_driveSpeedThreshold < v && (self->targetCurve->openEnds & 2)) {
                sub = self->contextMode == PLAYER_CONTEXT_MODE_SNEAK ? 0x12 : 0x13;
            }
            if (self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
                SetPlayerOnOffPhase(self, 3);
            }
        }
        self->heading = heading;
        // Entering goes on until the player faces the heading.
        if (self->subState == PLAYER_SUBSTATE_CONTEXT_ENTER) {
            f32 off = __builtin_fabsf(WrapAngle(ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x) - self->heading));
            if (g_contextEnterTurnLimit < off) {
                sub = PLAYER_SUBSTATE_CONTEXT_ENTER;
            }
        }
        break;
    }
    case PLAYER_CONTEXT_MODE_BARREL:
        if (self->subState == PLAYER_SUBSTATE_CONTEXT_IDLE || self->subState == PLAYER_SUBSTATE_CONTEXT_MOVE) {
            if (0.0f < self->stickLevel) {
                sub = PLAYER_SUBSTATE_CONTEXT_MOVE;
                SetPlayerBlendWeights(self->stickHeading, self->stickLevel, self, self->barrelItems, self->barrelBlend);
            } else {
                Vu0::Q(self->headingVelocity) = Vu0::Zero();
                sub = PLAYER_SUBSTATE_CONTEXT_IDLE;
            }
        }
        break;
    case PLAYER_CONTEXT_MODE_INVISIBLE:
        if (GetUsableVaultRewards() & VAULT_REWARD_INVISIBLE_MOVE) {
            if (0.0f < self->stickLevel) {
                sub = PLAYER_SUBSTATE_CONTEXT_MOVE;
                SetPlayerBlendWeights(self->stickHeading, self->stickLevel * g_invisibleMoveStickScale, self, self->sixWayItems, self->sixWayBlend);
            } else {
                Vu0::Q(self->headingVelocity) = Vu0::Zero();
                sub = PLAYER_SUBSTATE_CONTEXT_IDLE;
            }
        } else {
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            sub = PLAYER_SUBSTATE_CONTEXT_IDLE;
        }
        break;
    case PLAYER_CONTEXT_MODE_SPIRE:
        self->heading = self->stickHeading;
        Vu0::Q(self->headingVelocity) = Vu0::Zero();
        break;
    case PLAYER_CONTEXT_MODE_RAIL: {
        // The rail's point and direction nearest the player; a sliding rail drops the player off
        // its ends.
        Rail* rec = self->targetTrack;
        BaseObject* frame = rec->parent;
        PathCurve* m = rec->curve;
        TransformPointBetweenFrames(0, (PlacedObject*)frame, (Vec4*)self->probeVertex, &a);
        if (m->vt->findNearestNearTime != 0) {
            m->vt->findNearestNearTime(m, self->trackPos, &a, 0, &b, &c, &self->trackPos, &self->trackDistance);
        }
        TransformPointBetweenFrames((PlacedObject*)frame, 0, &b, &d);
        TransformDirectionBetweenFrames((PlacedObject*)frame, 0, &c, &e);
        if (rec->slides != 0 && m->wrap == 0) {
            if (self->trackPos <= 0.0f || m->times[m->count - 1] <= self->trackPos) {
                mode = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_FALL;
                break;
            }
        }
        // The way to walk: the stick along the rail's direction (or its steering guide's), picked
        // and kept as on a path.
        e.z = 0.0f;
        *(Vu0::Vec*)&e = NormalizeOrElse(Vu0::Vec::Of(e), Vu0::Vec::Of(g_unitXVector));
        f32 angle = ArctangentOfRatio(e.y, e.x);
        ComputePolarOffset((Vec3*)&h, self->stickHeading, 1.0f, 0.0f);
        if (rec->steerGuide == 0) {
            f = e;
        } else {
            BaseObject* frame2 = rec->steerGuide->parent;
            TransformPointBetweenFrames(0, (PlacedObject*)frame2, (Vec4*)self->probeVertex, &i);
            PathCurve* m2 = rec->steerGuide->curve;
            if (m2->vt->findNearestPoint != 0) {
                m2->vt->findNearestPoint(m2, &i, 0, 0, &j, 0, 0);
            }
            TransformDirectionBetweenFrames((PlacedObject*)frame2, 0, &j, &f);
        }
        f.z = 0.0f;
        *(Vu0::Vec*)&f = NormalizeOrElse(Vu0::Vec::Of(f), Vu0::Vec::Of(g_unitXVector));
        f32 along = Vu0::ToFloat(Vu0::Dot(Vu0::Q(h), Vu0::Q(f)));
        switch (self->pathStickSide) {
        case 0:
            if (self->stickLevel < 0.25f) {
                self->pathStickSide = -1;
            } else if (along < -0.7f) {
                self->pathStickSide = 1;
            }
            break;
        case 1:
            if (self->stickLevel < 0.25f) {
                self->pathStickSide = -1;
            } else if (0.7f < along) {
                self->pathStickSide = 0;
            }
            break;
        case -1:
            if (0.35f < pad->stickMagnitude) {
                if (0.0f <= along) {
                    self->pathStickSide = 0;
                } else {
                    self->pathStickSide = 1;
                }
            }
            break;
        }
        switch (self->pathStickSide) {
        case 0:
            self->trackReversed = 0;
            break;
        case 1:
            self->trackReversed = 1;
            break;
        }
        // How far to walk: the stick, short of the rail's ends; a sliding rail walks not at all.
        if (rec->slides != 0) {
            along = 0.0f;
        } else {
            i.y = -self->railItems[0].velocity.x;
            i.x = -self->railItems[1].velocity.x;
            i.z = g_railEdgeRampTime;
            if (m->wrap != 0) {
                end = i.x;
            } else if (self->trackReversed != 0) {
                ApproachValueWithRamp(self->trackDistance, g_targetPathEdgeInset, g_frameDt, (RampProfile*)&i, &end);
                end = -end;
            } else {
                ApproachValueWithRamp(self->trackDistance, m->vt->endLength(m) - g_targetPathEdgeInset, g_frameDt, (RampProfile*)&i, &end);
            }
            f32 r = (end - i.y) / (i.x - i.y);
            along = ClampBetween(self->stickLevel, 0.0f, r);
        }
        if (self->trackReversed != 0) {
            angle = WrapAngle(angle + 3.14159274f);
        }
        if (0.0f < along) {
            sub = PLAYER_SUBSTATE_CONTEXT_MOVE;
            SetPlayerBlendWeights(angle, along, self, self->railItems, self->railBlend);
        } else {
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->heading = angle;
            sub = PLAYER_SUBSTATE_CONTEXT_IDLE;
        }
        break;
    }
    case PLAYER_CONTEXT_MODE_REACH:
        AimPlayerAtTarget(self);
    default:
        Vu0::Q(self->headingVelocity) = Vu0::Zero();
        break;
    }
    SetPlayerState(self, mode, sub);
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
    Rail* rec = self->targetTrack;
    PathCurve* m = rec->curve;
    BaseObject* frame = rec->parent;
    f32 off = probe->point.x;
    if (self->trackReversed != 0) {
        off = -off;
    }
    f32 limit = m->vt->endLength(m);
    f32 along;
    if (m->wrap != 0) {
        along = WrapModulo(self->trackDistance + off, limit);
    } else {
        along = ClampBetween(self->trackDistance + off, *m->lengths, limit);
    }
    if (m->vt->sampleAtLength != 0) {
        m->vt->sampleAtLength(m, along, &pos, 0);
    }
    TransformPointBetweenFrames((PlacedObject*)frame, self, &pos, &localPoint);
    if (CollectBoundsSpans(&probe->end, &probe->point, &localPoint, probe->radius, 1, &span) > 0) {
        // the object's class is not known
        Vu0::Q(*(Vec4*)(footPart + 0x20)) = Vu0::Sub(Vu0::Q(span.q[1]), Vu0::Q(probe->point));
    }
}

// The per-frame update of the player's state 6 by sub-state: CONTEXT_SNEAK and CONTEXT_MOVE update
// the animation blend weights for the target mode (eight- or six-entry blend) and play the
// phase-crossing sounds for the animation's phase, with the push limit kept in CONTEXT_SNEAK;
// CONTEXT_IDLE on a track measures both foot
// probes and collects the spans they touch.
void UpdatePlayerTargetPhase(Player* self)
{
    switch (self->subState) {
    case PLAYER_SUBSTATE_CONTEXT_SNEAK: {
        BlendSlot* slots;
        BlendAnimationView* n;
        void* sounds;
        switch (self->contextMode) {
        case PLAYER_CONTEXT_MODE_SNEAK:
            slots = self->sneakSlots;
            n = self->sneakBlend;
            sounds = &self->phaseSoundStates[3];
            break;
        case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
            slots = self->sneakReversedSlots;
            n = self->sneakReversedBlend;
            sounds = &self->phaseSoundStates[4];
            break;
        case PLAYER_CONTEXT_MODE_INVISIBLE:
            slots = self->eightWaySlots;
            n = self->eightWayBlend;
            sounds = &self->phaseSoundStates[1];
            break;
        }
        UpdateEightEntryBlendWeights(self, slots, n);
        PhasePlayer* ph = (PhasePlayer*)self->stateAnimPlayer;
        f32 t = WrapModulo((ph->time + g_phaseTimeOffset * ph->speed) / ph->clip->length, 1.0f);
        // With the player's own on/off object forced, keep the peak weight of the side clip of the
        // camera phase (1 or 2).
        if (self->forcedOnOffObject == self->ownOnOffObject) {
            s32 m = self->onOffPhase;
            if (m < 3) {
                if (m > 0) {
                    if (m == 1) self->sneakPeakWeight >?= self->sneakSlots[1].weight; else self->sneakPeakWeight >?= self->sneakSlots[0].weight;
                }
            }
        }
        PlayPhaseCrossingSound(self, (f32*)sounds, t);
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
        PhasePlayer* ph = (PhasePlayer*)self->stateAnimPlayer;
        f32 t = WrapModulo((ph->time + g_phaseTimeOffset * ph->speed) / ph->clip->length, 1.0f);
        PlayPhaseCrossingSound(self, (f32*)self->phaseSoundStates, t);
        break;
    }
    case PLAYER_SUBSTATE_CONTEXT_IDLE:
        if (self->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
            f32 k = 5.0f;
            u8* probeA = (u8*)&self->footProbeA;
            MeasurePlayerFootProbe(self, self->footTipA, self->legPartA, self->footPartA, k, probeA);
            u8* probeB = (u8*)&self->footProbeB;
            MeasurePlayerFootProbe(self, self->footTipB, self->legPartB, self->footPartB, k, probeB);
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
    Vec4 dir0;
    Vec4 world;
    Vec4 dir;
    Vec4 k;
    s32 code;
    switch (self->contextMode) {
    case PLAYER_CONTEXT_MODE_SPIRE:
        ConvertPositionToWorld(self->targetNode, &pos);
        AddPlayerObjectContacts(self, 0x23, self->targetNode, &pos, 0, (Vec4*)self->probeVertex);
        break;
    case PLAYER_CONTEXT_MODE_RAIL: {
        Rail* rec = self->targetTrack;
        BaseObject* frame = rec->parent;
        PathCurve* m = rec->curve;
        TransformPointBetweenFrames(0, (PlacedObject*)frame, (Vec4*)self->probeVertex, &pos);
        if (m->vt->findNearestNearTime != 0) {
            m->vt->findNearestNearTime(m, self->trackPos, &pos, 0, &localPoint, &dir0, &self->trackPos, &self->trackDistance);
        }
        TransformPointBetweenFrames((PlacedObject*)frame, 0, &localPoint, &world);
        TransformDirectionBetweenFrames((PlacedObject*)frame, 0, &dir0, &dir);
        code = 0x22;
        // Moving out past an open, non-sliding rail's end: the contact holds the player at the end
        // (code 0x2A).
        if (self->targetTrack->slides == 0 && m->wrap == 0) {
            f32 along = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(self->velocity), Vu0::Q(dir)));
            f32 side = -Vu0::ToFloat(Vu0::Dot(Vu0::Rotate(self->rot, Vu0::Q(self->headingVelocity)), Vu0::Q(dir)));
            if (along < -2.0f || side < 2.0f) {
                f32 lim = m->lengths[0] + g_targetPathEdgeInset;
                if (self->trackDistance < lim) {
                    if (m->vt->sampleAtLength != 0) {
                        m->vt->sampleAtLength(m, lim, &localPoint, 0);
                    }
                    TransformPointBetweenFrames((PlacedObject*)frame, 0, &localPoint, &world);
                    code = 0x2A;
                    goto call;
                }
            }
            if (2.0f < along || -2.0f < side) {
                f32 lim = m->lengths[m->count - 1] - g_targetPathEdgeInset;
                if (lim < self->trackDistance) {
                    if (m->vt->sampleAtLength != 0) {
                        m->vt->sampleAtLength(m, lim, &localPoint, 0);
                    }
                    TransformPointBetweenFrames((PlacedObject*)frame, 0, &localPoint, &world);
                    Vu0::Q(k) = Vu0::FromFloat(-1.0f);
                    Vu0::Q(dir) = Vu0::MulX(Vu0::Q(dir), Vu0::Q(k));
                    code = 0x2A;
                    goto call;
                }
            }
        }
    call:
        AddPlayerObjectContacts(self, code, self->targetTrack, &world, &dir, (Vec4*)self->probeVertex);
        break;
    }
    }
}

// Changes the player's on/off phase n (stamping the time): phases 1 and 2 set cameraSpringMode to 2
// when the forced on/off object is the player's own and to 0 otherwise, phase 3 sets it to 1.
void SetPlayerOnOffPhase(Player* self, s32 n)
{
    if (n == self->onOffPhase) {
        return;
    }
    self->onOffPhase = n;
    self->onOffPhaseTime = g_gameClock.time;
    self->sneakPeakWeight = 0.0f;
    if (n <= 0) {
        return;
    }
    if (n >= 3) {
        if (n == 3) {
            self->cameraSpringMode = 1;
        }
        return;
    }
    {
        OnOffObject* v = self->forcedOnOffObject;
        if (v == self->ownOnOffObject) {
            self->cameraSpringMode = 2;
        } else {
            self->cameraSpringMode = 0;
        }
    }
}

// Puts the player's own on/off object back to its defaults (state 5, defaults block, no object)
// and forces its state to 0.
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

// The definition's parameters in the order the call below writes them: retail's caller
// evaluates its float arguments there, and only their place in the list decides that.

// The step of state 6: on a sliding rail, gravity along the rail (scaled by slideGravityScale)
// drives the player, the push kept within a ramp toward the rail's slide speed limit either way.
// Then the default steering.
void StepPlayerAlongTarget(Player* self)
{
    Vec4 dir;
    Vec4 force;
    Vec4 k;
    f32 bounds[2];
    if (self->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
        Rail* rec = self->targetTrack;
        if (rec->slides != 0) {
            PathCurve* m = rec->curve;
            if (m->vt->sampleAtTime != 0) {
                m->vt->sampleAtTime(m, self->trackPos, 0, &dir);
            }
            TransformDirectionBetweenFrames((PlacedObject*)rec->parent, 0, &dir, &dir);
            f32 down = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(dir), Vu0::Q(self->gravity)));
            f32 along = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(dir), Vu0::Q(self->velocity)));
            float* ramp = g_railSpeedRamp;
            ApproachValueWithRamp(along, rec->slideSpeedLimit, g_gameClock.dt, (RampProfile*)ramp, &bounds[0]);
            ApproachValueWithRamp(along, -rec->slideSpeedLimit, g_gameClock.dt, (RampProfile*)ramp, &bounds[1]);
            f32 v = rec->slideGravityScale * down;
            f32 hi = bounds[0];
            f32 lo = bounds[1];
            if (v < lo) {
                v = lo;
            } else if (hi < v) {
                v = hi;
            }
            Vu0::Q(k) = Vu0::FromFloat(v - down);
            Vu0::Q(force) = Vu0::MulX(Vu0::Q(dir), Vu0::Q(k));
            AddColliderForce(self, &force);
        }
    }
    ApplyPlayerDefaultSteering(self);
}

// Whether no guard squad of the world (up to 64, class 0x89) is searching or alerted; true when
// there are no squads.
s32 HasNoAlertedGuardSquad(Player* self)
{
    void* arr[64];
    s32 n = GatherObjectsById(self->world, 5, 0x89, 0, 0x40, arr);
    for (s32 i = 0; i < n; i++) {
        GuardSquad* squad = (GuardSquad*)arr[i];
        s32 state = squad->state;
        if (state < AGENT_SQUAD_STATE_EMPTY) {
            if (state > AGENT_SQUAD_STATE_CALM) {
                return 0;
            }
        }
    }
    return 1;
}
