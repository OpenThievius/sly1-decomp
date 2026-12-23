// SPDX-License-Identifier: CC0-1.0
// Sly's leaps to a target: the arc of a leap, the choice of a landing, and the safe places he stood on, where
// he is tossed back to when no other landing will do.
#include "common.h"
#include "target_hit.h"
#include "class_id.h"
#include "game_clock.h"
#include "controllable.h"
#include "collider.h"
#include "base_object.h"
#include "placed_object.h"
#include "path_curve_object.h"
#include "point_object.h"
#include "transform_object.h"
#include "vu0.h"
#include "player_state.h"
#include "object_finder.h"
#include "math_constants.h"
#include "functions/base_object.h"
#include "functions/collider_span.h"
#include "functions/curve_segment.h"
#include "functions/heap.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_climb.h"
#include "functions/climbable.h"
#include "functions/sneak_targets.h"
#include "functions/world.h"
#include "pose_source.h"
#include "functions/sort.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_move.h"
#include "functions/memory_set.h"
#include "functions/player_leap.h"
#include "libm.h"
#include "scalar_math.h"

// The durations of a leap that ChooseTargetArcTime tries (g_targetArcDurations, which ends in a 0).
#define TARGET_ARC_DURATION_COUNT 9
// From Sly's position down to his feet, along which a leap is tested.
#define TARGET_ARC_SAMPLE_DROP 75.0f
// The length of a leap that a landing is first judged by.
#define TARGET_ARC_TRIAL_DURATION 0.7f

// The costs of a bad landing (ScoreTargetCandidate); over LANDING_COST_ACCEPTABLE the safe places are tried.
#define LANDING_COST_NO_FLOOR 2000.0f
#define LANDING_COST_NO_HEADROOM 2000.0f
#define LANDING_COST_NO_FOOTING 1500.0f
#define LANDING_COST_ACCEPTABLE 1000.0f

// Places this near are the same (RecordPlayerSafePlace).
#define SAFE_PLACE_RADIUS 50.0f

// Where Sly's position is as he lands, from the target: standing on it, or hanging from a hook.
Vec4 g_targetArcEndOffset = { 0.0f, 0.0f, 75.0f, 0.0f };
Vec4 g_hookArcEndOffset = { 0.0f, 0.0f, -225.0f, 0.0f };
f32 g_climbableArcBackOffset = -75.0f;
f32 g_targetArcDurations[] = { 0.7f, 0.8f, 0.9f, 1.0f, 1.2f, 1.4f, 1.6f, 1.8f, 2.0f, 0.0f };
// The points around a landing that must have floor under them.
Vec4 g_landingFootingOffsets[] = {
    { 40.0f, 0.0f, 0.0f, 0.0f },
    { 28.3f, 28.3f, 0.0f, 0.0f },
    { 0.0f, 40.0f, 0.0f, 0.0f },
    { -28.3f, 28.3f, 0.0f, 0.0f },
    { -40.0f, 0.0f, 0.0f, 0.0f },
    { -28.3f, -28.3f, 0.0f, 0.0f },
    { 0.0f, -40.0f, 0.0f, 0.0f },
    { 28.3f, -28.3f, 0.0f, 0.0f },
};
Vec4 g_landingSearchMargin = { 200.0f, 200.0f, 200.0f, 0.0f };
// The cost of a landing by its distance from a guard.
PaddedQuadratic g_landingCrowdCostCurve = { { 400.0f, -1.0f, 0.0f } };
ValueRange g_landingCrowdCostRange = { 0.0f, 1000.0f };

// Gives the leap that takes Sly to a target in duration seconds, which may move meanwhile: the velocity he
// leaves with, where he lands and the velocity he lands with. Any of the three may be 0.
void ComputeTargetArc(Player* self, TargetHit* target, f32 duration, Vec4* outLaunchVelocity,
                      Vec4* outEndPosition, Vec4* outEndVelocity)
{
    Vec4 endPos;
    Vec4 launchVelocity;
    Vec4 endVelocity;
    Vec4 endOffset = g_targetArcEndOffset;
    PlacedObject* parent;
    if (target->obj) {
        parent = target->obj->parent;
        if (IsObjectOfKind(target->obj, CLASS_HOOK_SPOT)) {
            endPos = ((TransformObject*)target->obj)->pos;
            endOffset = g_hookArcEndOffset;
        } else if (IsObjectOfKind(target->obj, CLASS_CLIMBABLE)) {
            Climbable* climbable = (Climbable*)target->obj;
            PathCurve* curve = climbable->curve;
            if (curve->vt->sampleAtLength) {
                curve->vt->sampleAtLength(curve, target->curveDistance, &endPos, NULL);
            }
            Mat3 frame;
            ComputeClimbFrameAt(self, climbable, &frame, target->curveDistance);
            Vu0::Q(endOffset) = Vu0::MulX(Vu0::Q(frame.r[0]), Vu0::LoadScalar(g_climbableArcBackOffset));
        } else if (IsObjectOfKind(target->obj, CLASS_SNEAK_CURVE)) {
            ComputePlaceOnSneakCurve((SneakCurve*)target->obj, &endPos, NULL, target->curveDistance);
            TransformPointBetweenFrames(NULL, parent, &endPos, &endPos);
        } else if (IsObjectOfKind(target->obj, CLASS_SNEAK_POINT)) {
            ComputePlaceOnSneakPoint((SneakPoint*)target->obj, &endPos, NULL, target->curveDistance);
            TransformPointBetweenFrames(NULL, parent, &endPos, &endPos);
        } else if (IsObjectOfKind(target->obj, CLASS_PATH_CURVE_OBJECT)) {
            PathCurve* curve = ((PathCurveObject*)target->obj)->curve;
            if (curve->vt->sampleAtLength) {
                curve->vt->sampleAtLength(curve, target->curveDistance, &endPos, NULL);
            }
        } else if (IsObjectOfKind(target->obj, CLASS_POINT_OBJECT)) {
            endPos = ((TransformObject*)target->obj)->pos;
        } else {
            endPos = g_zeroVector;
        }
    } else {
        parent = NULL;
        endPos = target->point;
    }
    // The target moves on during the leap
    endVelocity = g_zeroVector;
    TransformStateAhead(parent, NULL, duration, &endPos, NULL, &endVelocity, NULL);
    u128 end = Vu0::Add(Vu0::Q(endPos), Vu0::Q(endOffset));
    u128 launch = Vu0::DivX(Vu0::Sub(end, Vu0::Q(self->worldPos)), Vu0::Scalar(duration));
    launch = Vu0::MulAddX(launch, Vu0::Q(self->gravity), Vu0::Scalar(duration * -0.5f));
    Vu0::Q(endPos) = end;
    Vu0::Q(launchVelocity) = launch;
    Vu0::Q(endVelocity) = Vu0::MulAddX(launch, Vu0::Q(self->gravity), Vu0::Scalar(duration));
    if (outLaunchVelocity) {
        Vu0::Q(*outLaunchVelocity) = launch;
    }
    if (outEndPosition) {
        *outEndPosition = endPos;
    }
    if (outEndVelocity) {
        *outEndVelocity = endVelocity;
    }
}

// Tosses Sly at a target, to land in duration seconds, or without a target to the best of his safe places in
// whatever time suits it.
void TossPlayerAtTarget(Player* self, TargetHit* target, f32 duration)
{
    Vec4 endPos;
    Vec4 launchVelocity;
    Vec4 endVelocity;
    TargetHit chosen;
    f32 time = duration;
    if (!target) {
        ChooseBestTargetCandidate(self, 0, NULL, &chosen, &time);
        target = &chosen;
    }
    ComputeTargetArc(self, target, time, &launchVelocity, &endPos, &endVelocity);
    self->landingPoseSource->endTime = g_gameClock.time + time;
    self->landingPoseSource->pos = endPos;
    self->landingPoseSource->velocity = endVelocity;
    self->descriptor()->setVelocity(self, &launchVelocity);
    self->tossTarget = *target;
    SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_TOSSED_TO_SAFETY);
}

// Gives the duration of a leap to a target that goes through the least geometry, a gentle leap before a strong
// one.
void ChooseTargetArcTime(Player* self, TargetHit* target, s32 count, Collider** list, f32* out)
{
    Vec4 start;
    Vec4 endPos;
    Vec4 launchVelocity;
    Vec4 endVelocity;
    Vec4 cur;
    Vec4 prev;
    ColliderSpan spans[8];
    f32 bestTime = F32_MAX;
    f32 bestScore = bestTime;
    start = self->worldPos;
    start.z -= TARGET_ARC_SAMPLE_DROP;
    for (u32 i = 0; i < TARGET_ARC_DURATION_COUNT; i++) {
        ComputeTargetArc(self, target, g_targetArcDurations[i], &launchVelocity, &endPos, &endVelocity);
        endPos.z -= TARGET_ARC_SAMPLE_DROP;
        prev = start;
        f32 blockedLength = 1.0f;
        for (f32 elapsed = 0.0f; elapsed < g_targetArcDurations[i]; elapsed += 0.25f) {
            EvaluateHermiteVectorSegment(g_targetArcDurations[i], MinF(g_targetArcDurations[i], elapsed + 0.25f), 1.0f,
                                         &start, &launchVelocity, &endPos, &endVelocity, &cur, NULL, NULL);
            s32 spanCount = CollectSpansOfColliders(&prev, &cur, count, list, ARRAY_COUNT(spans), spans);
            for (s32 k = 0; k < spanCount; k++) {
                blockedLength += Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(spans[k].point[0]), Vu0::Q(spans[k].point[1]))));
            }
            prev = cur;
        }
        f32 score = blockedLength * Vu0::ToFloat(Vu0::Length(Vu0::Q(launchVelocity)));
        if (score < bestScore) {
            bestScore = score;
            bestTime = g_targetArcDurations[i];
        }
    }
    *out = bestTime;
}

// Gives the cost of landing on a candidate, 0 for a good place: the worst of having no floor, no headroom or
// no footing there and of having a guard nearby. *out is the candidate, moved onto the floor, and *outTime how
// long to leap for.
f32 ScoreTargetCandidate(Player* self, TargetHit* candidate, s32 guardCount, Character** guards, TargetHit* out, f32* outTime)
{
    typedef Vu0::Vec Vec;
    PushBackMemoryMark();
    Vec4 lo;
    Vec4 hi;
    Vec4 landing;
    ComputeTargetArc(self, candidate, TARGET_ARC_TRIAL_DURATION, NULL, &landing, NULL);
    f32 score = 0.0f;
    Vu0::Q(hi) = Vu0::Max(Vec::Of(self->worldPos), Vec::Of(landing)).q;
    Vu0::Q(lo) = Vu0::Min(Vec::Of(self->worldPos), Vec::Of(landing)).q;
    hi.z += 200.0f;
    Vu0::Q(lo) = Vu0::Sub(Vec::Of(lo), Vec::Of(g_landingSearchMargin)).q;
    Vu0::Q(hi) = Vu0::Add(Vec::Of(hi), Vec::Of(g_landingSearchMargin)).q;
    s32 count;
    Collider** list;
    GatherCollidersInBox(self->world, self, &lo, &hi, NULL, NULL, &count, &list);
    TargetHit hit = *candidate;
    // An object to land on is good as it is; a bare point needs a floor, headroom and footing
    if (!candidate->obj) {
        Vec4 top;
        Vec4 bottom;
        ColliderSpan span;
        top = bottom = landing;
        top.z += 125.0f;
        bottom.z -= 175.0f;
        if (!FindFirstColliderOnSegment(0, &top, &bottom, count, list, &span) || span.time[0] == score ||
            span.normal[0].z < 0.7f) {
            score = MaxF(LANDING_COST_NO_FLOOR, score);
            hit.point = landing;
        } else {
            hit.point = span.point[0];
        }
        top = bottom = hit.point;
        top.z += 180.0f;
        bottom.z += 5.0f;
        if (FindFirstColliderOnSegment(0, &top, &bottom, count, list, &span)) {
            score = MaxF(LANDING_COST_NO_HEADROOM, score);
        }
        for (u32 i = 0; i < ARRAY_COUNT(g_landingFootingOffsets); i++) {
            Vu0::Q(top) = Vu0::Q(bottom) = Vu0::Add(Vec::Of(hit.point), Vec::Of(g_landingFootingOffsets[i])).q;
            top.z += 50.0f;
            bottom.z -= 30.0f;
            if (!FindFirstColliderOnSegment(0, &top, &bottom, count, list, &span)) {
                score = MaxF(LANDING_COST_NO_FOOTING, score);
                break;
            }
        }
    }
    for (s32 j = 0; j < guardCount; j++) {
        Character* guard = guards[j];
        // Where the guard's position would be if it stood there
        Vec4 at;
        if (guard->mesh.verts) {
            f32 drop = -guard->probeDepth - guard->mesh.verts[guard->probeIndex].z;
            Vu0::Q(at) = Vu0::MulAddX(Vec::Of(hit.point), Vec::Of(g_unitZVector), Vec::Scalar(drop)).q;
        } else {
            at = hit.point;
        }
        f32 dist = Vu0::ToFpuFloat(Vu0::Length(Vu0::Sub(Vec::Of(guard->worldPos), Vec::Of(at))).q) - guard->outerRadius;
        score = MaxF(g_landingCrowdCostRange.Clamp(g_landingCrowdCostCurve.Eval(dist)), score);
    }
    f32 time;
    ChooseTargetArcTime(self, &hit, count, list, &time);
    PopBackMemoryMark();
    *out = hit;
    *outTime = time;
    return score;
}

// Sort comparator: the candidate nearer Sly first.
s32 CompareLandingDistance(TargetHit* a, TargetHit* b)
{
    f32 da = Vu0::Distance(a->point, g_player->worldPos);
    f32 db = Vu0::Distance(b->point, g_player->worldPos);
    return da < db ? -1 : 1;
}

// The curve of a path that is only known as an object.
static inline PathCurve* CurveOfPath(BaseObject* path)
{
    return ((PathCurveObject*)path)->curve;
}

// Gives how far along a path the point nearest to Sly is, if its curve can tell.
static inline void FindDistanceAlongPath(Player* self, BaseObject* path, f32* distance)
{
    Vec4 playerInFrame;
    Vec4* point = &playerInFrame;
    TransformPointBetweenFrames(NULL, path->parent, &self->worldPos, point);
    PathCurve* curve = CurveOfPath(path);
    if (curve->vt->findNearestPoint) {
        curve->vt->findNearestPoint(curve, point, NULL, NULL, NULL, NULL, distance);
    }
}

// Lists the objects that are in the level as places to land on, the nearest to Sly first. Returns how many.
static inline s32 ListTargetCandidates(Player* self, s32 itemCount, BaseObject** items, TargetHit* candidates)
{
    s32 candidateCount = 0;
    for (s32 i = 0; i < itemCount; i++) {
        BaseObject* node = items[i];
        if (IsObjectAttached(node)) {
            TargetHit* candidate = &candidates[candidateCount++];
            candidate->obj = node;
            if (IsObjectOfKind(node, CLASS_PATH_CURVE_OBJECT)) {
                FindDistanceAlongPath(self, node, &candidate->curveDistance);
            } else {
                candidate->curveDistance = 0;
            }
            ComputeTargetArc(self, candidate, TARGET_ARC_TRIAL_DURATION, NULL, &candidate->point, NULL);
        }
    }
    SortElements(candidates, candidateCount, sizeof(TargetHit), (ElementCompareFn)CompareLandingDistance);
    return candidateCount;
}

// The search of ChooseBestTargetCandidate. It marks the back memory and allocates from it; the caller frees it.
static inline void SearchTargetCandidates(Player* self, s32 itemCount, BaseObject** items, TargetHit* out, f32* outTime)
{
    Character* guards[32];
    TargetHit hit;
    f32 arcTime;
    f32 score;
    s32 guardCount = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_AGENT, NULL,
                                          ARRAY_COUNT(guards), (PlacedObject**)guards);
    PushBackMemoryMark();
    TargetHit* candidates = (TargetHit*)AllocateZeroedBackMemory(itemCount * sizeof(TargetHit));
    s32 candidateCount = ListTargetCandidates(self, itemCount, items, candidates);
    f32 best = F32_MAX;
    for (s32 i = 0; i < candidateCount; i++) {
        score = ScoreTargetCandidate(self, &candidates[i], guardCount, guards, &hit, &arcTime);
        if (score < best) {
            best = score;
            *out = hit;
            *outTime = arcTime;
            if (best == 0.0f) {
                return;
            }
        }
    }
    if (best <= LANDING_COST_ACCEPTABLE) {
        return;
    }
    for (s32 i = 0; i < self->safePlaceCount; i++) {
        SafePlace* place = &self->safePlaces[i];
        if (!place->obj || IsObjectAttached(place->obj)) {
            // A safe place begins like a target
            score = ScoreTargetCandidate(self, (TargetHit*)place, guardCount, guards, &hit, &arcTime);
            if (score < best) {
                best = score;
                *out = hit;
                *outTime = arcTime;
                if (best == 0.0f) {
                    return;
                }
            }
        }
    }
    if (best == F32_MAX) {
        FillMemory(out, 0, sizeof(TargetHit));
        out->obj = NULL;
        out->point = self->worldPos;
        out->point.z -= 75.0f;
        *outTime = 0.75f;
    }
}

// Gives the best of some objects to land on and how long to leap for, preferring the nearest of the good ones,
// or if they are all bad one of Sly's safe places. With none of either he drops straight down.
void ChooseBestTargetCandidate(Player* self, s32 itemCount, BaseObject** items, TargetHit* out, f32* outTime)
{
    SearchTargetCandidates(self, itemCount, items, out, outTime);
    PopBackMemoryMark();
}

// Keeps the safe places Sly stood on last, the current one first: a point on the ground, or a place on what he
// swings, climbs, slides or balances on. Nothing is kept while he is in the air or hurt, or on what the level
// marks as unsafe.
void RecordPlayerSafePlace(Player* self)
{
    Vec4 pos = g_zeroVector;
    union {
        SafePlace saved;
        Vec4 pointPos;
    };
    BaseObject* obj = NULL;
    f32 curveDistance = 0.0f;
    switch (self->state) {
    case PLAYER_STATE_SWING: {
        HookSpot* hook = self->swingHook;
        if (hook->isUnsafePlace != 0) {
            return;
        }
        obj = hook;
        break;
    }
    case PLAYER_STATE_CONTEXT:
        switch (self->contextMode) {
        case PLAYER_CONTEXT_MODE_RAIL: {
            Rail* rail = self->rail;
            if (rail->isUnsafePlace != 0) {
                return;
            }
            obj = rail;
            curveDistance = self->railDistance;
            break;
        }
        case PLAYER_CONTEXT_MODE_SPIRE: {
            SpirePoint* spire = self->spire;
            if (spire->isUnsafePlace != 0) {
                return;
            }
            obj = spire;
            break;
        }
        case PLAYER_CONTEXT_MODE_SNEAK: {
            SneakCurve* curve = self->sneakCurve;
            if (curve) {
                if (curve->isUnsafePlace != 0) {
                    return;
                }
                obj = curve;
                curveDistance = self->sneakCurvePos;
            } else {
                SneakPoint* point = self->sneakPoint;
                if (point->isUnsafePlace != 0) {
                    return;
                }
                obj = point;
                ConvertPositionToWorld(point, &pointPos);
                Vu0::Q(saved.point) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(pointPos));
                curveDistance = ArctangentOfRatio(saved.point.y, saved.point.x) * self->sneakPoint->circleRadius;
            }
            break;
        }
        case PLAYER_CONTEXT_MODE_VAULT:
            return;
        default:
            // On the ground, as in the states below.
            if (self->groundContact == 0
                || (self->groundContactPart
                    && (self->groundContactPart->colliderFlags & COLLIDER_FLAG_UNSAFE_PLACE) != 0)) {
                return;
            }
            pos = self->groundContactPoint;
            break;
        }
        break;
    case PLAYER_STATE_AIR:
    case PLAYER_STATE_HURT:
    case PLAYER_STATE_LEDGE_HANG:
    case PLAYER_STATE_SCRIPTED:
        return;
    case PLAYER_STATE_STAND:
    case PLAYER_STATE_RUN:
    case PLAYER_STATE_STRAFE:
    case PLAYER_STATE_KEY_SCENE:
    case PLAYER_STATE_DIVE:
    case PLAYER_STATE_BINOCUCOM:
    case PLAYER_STATE_ROLL:
    case PLAYER_STATE_DECOY:
    case PLAYER_STATE_STUN:
    case PLAYER_STATE_MINE:
        if (self->groundContact == 0
            || (self->groundContactPart
                && (self->groundContactPart->colliderFlags & COLLIDER_FLAG_UNSAFE_PLACE) != 0)) {
            return;
        }
        pos = self->groundContactPoint;
        break;
    case PLAYER_STATE_CLIMB: {
        Climbable* climbable = self->climbable;
        if (climbable->isUnsafePlace != 0) {
            return;
        }
        curveDistance = self->climbPos;
        obj = climbable;
        break;
    }
    default:
        break;
    }
    // The place he was at becomes the second. If the new one is in the list already it is taken from there, so
    // that going back and forth does not fill the list
    s32 i;
    for (i = 1; i < self->safePlaceCount; i++) {
        SafePlace* place = &self->safePlaces[i];
        s32 isSamePlace = obj == place->obj
            && Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(pos), Vu0::Q(place->point)))) < SAFE_PLACE_RADIUS
                       && fabsf(curveDistance - place->curveDistance) < SAFE_PLACE_RADIUS;
        if (isSamePlace) {
            if (i != 1) {
                saved = *place;
                MoveMemory(&self->safePlaces[2], &self->safePlaces[1], (i - 1) * sizeof(SafePlace));
                self->safePlaces[1] = saved;
            }
            break;
        }
    }
    if (i >= self->safePlaceCount) {
        if ((u32)self->safePlaceCount < ARRAY_COUNT(self->safePlaces)) {
            self->safePlaceCount++;
        }
        MoveMemory(&self->safePlaces[1], &self->safePlaces[0], self->safePlaceCount * sizeof(SafePlace) - sizeof(SafePlace));
        FillMemory(&self->safePlaces[0], 0, sizeof(SafePlace));
    }
    self->safePlaces[0].obj = obj;
    self->safePlaces[0].point = pos;
    self->safePlaces[0].curveDistance = curveDistance;
    self->safePlaces[0].time = g_gameClock.time;
}
