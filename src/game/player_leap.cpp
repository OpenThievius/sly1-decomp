// SPDX-License-Identifier: CC0-1.0
// Sly's leaps to a target: the arc of a leap, the choice of a landing, and the safe places he stood on, where
// he is tossed back to when no other landing will do.
#include "common.h"
#include "heading_direction.h"
#include "target_hit.h"
#include "class_id.h"
#include "game_clock.h"
#include "player.h"
#include "collider.h"
#include "base_object.h"
#include "placed_object.h"
#include "path_curve_object.h"
#include "point_object.h"
#include "aim_spot.h"
#include "vu0.h"
#include "player_state.h"
#include "object_finder.h"
#include "math_constants.h"
#include "functions/base_object.h"
#include "functions/collider_span.h"
#include "functions/curve_segment.h"
#include "functions/heap.h"
#include "functions/placed_object.h"
#include "functions/object_class.h"
#include "functions/player.h"
#include "functions/player_climb.h"
#include "functions/point_object.h"
#include "functions/sneak_targets.h"
#include "functions/world.h"
#include "pose_source.h"
#include "functions/sort.h"
#include "functions/object_finder.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_move.h"
#include "functions/memory_set.h"
#include "functions/player_leap.h"
#include "libm.h"
#include "scalar_math.h"

// The time between the points at which ChooseTargetArcTime tests a leap, in seconds.
#define TARGET_ARC_STEP 0.25f
// The length of a leap that a landing is first judged by.
#define TARGET_ARC_TRIAL_DURATION 0.7f

// The costs of a bad landing (ScoreTargetCandidate); over LANDING_COST_ACCEPTABLE the safe places are tried.
#define LANDING_COST_NO_FLOOR 2000.0f
#define LANDING_COST_NO_HEADROOM 2000.0f
#define LANDING_COST_NO_FOOTING 1500.0f
#define LANDING_COST_ACCEPTABLE 1000.0f

// Where a landing on a bare point is looked at (ScoreTargetCandidate): for a floor, above and below Sly's position as
// he lands; for headroom, the stretch between these heights over the floor; for footing, above and below the floor
// at each of g_landingFootingOffsets.
#define LANDING_FLOOR_PROBE_ABOVE 125.0f
#define LANDING_FLOOR_PROBE_BELOW 175.0f
#define LANDING_HEADROOM_BOTTOM 5.0f
#define LANDING_HEADROOM_TOP 180.0f
#define LANDING_FOOTING_PROBE_ABOVE 50.0f
#define LANDING_FOOTING_PROBE_BELOW 30.0f
// The box it gathers colliders in reaches this much higher than g_landingSearchMargin asks.
#define LANDING_SEARCH_RISE 200.0f
// How long he drops for when there is nowhere to land.
#define DROP_IN_PLACE_DURATION 0.75f

// Places this near are the same (RecordPlayerSafePlace).
#define SAFE_PLACE_RADIUS 50.0f

// Where Sly's position is as he lands, from the target: standing on it, or hanging from a hook.
Vec4 g_targetArcEndOffset = { 0.0f, 0.0f, PLAYER_FOOT_DEPTH, 0.0f };
Vec4 g_hookArcEndOffset = { 0.0f, 0.0f, -225.0f, 0.0f };
f32 g_climbableArcBackOffset = -75.0f;
// The durations of a leap that ChooseTargetArcTime tries.
f32 g_targetArcDurations[] = { 0.7f, 0.8f, 0.9f, 1.0f, 1.2f, 1.4f, 1.6f, 1.8f, 2.0f };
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

// Works out the leap that takes Sly to a target, which may move meanwhile, in duration seconds: the velocity
// he leaves with, where he lands and the velocity he lands with. Any of the three outputs may be null.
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
            SAMPLE_CURVE_AT_LENGTH(climbable->curve, target->curveDistance, &endPos, NULL);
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
            SAMPLE_CURVE_AT_LENGTH(curve, target->curveDistance, &endPos, NULL);
        } else if (IsObjectOfKind(target->obj, CLASS_POINT_OBJECT)) {
            endPos = ((PointObject*)target->obj)->pos;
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
    u128 launch = Vu0::MulAddX(Vu0::DivX(Vu0::Sub(end, Vu0::Q(self->worldPos)), Vu0::Scalar(duration)),
                               Vu0::Q(self->gravity), Vu0::Scalar(duration * -0.5f));
    Vu0::Q(endPos) = end;
    Vu0::Q(launchVelocity) = launch;
    Vu0::Q(endVelocity) = Vu0::MulAddX(launch, Vu0::Q(self->gravity), Vu0::Scalar(duration));
    if (outLaunchVelocity) {
        *outLaunchVelocity = launchVelocity;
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

// Chooses the duration of the leap to a target: the one for which the length of the leap inside geometry, plus 1,
// times the speed he leaves with is least.
void ChooseTargetArcTime(Player* self, TargetHit* target, s32 count, Collider** list, f32* out)
{
    Vec4 start = self->worldPos;
    Vec4 endPos;
    Vec4 launchVelocity;
    Vec4 endVelocity;
    Vec4 cur;
    Vec4 prev;
    ColliderSpan spans[8];
    f32 bestTime = F32_MAX;
    f32 bestScore = F32_MAX;
    start.z -= PLAYER_FOOT_DEPTH;
    for (u32 i = 0; i < ARRAY_COUNT(g_targetArcDurations); i++) {
        ComputeTargetArc(self, target, g_targetArcDurations[i], &launchVelocity, &endPos, &endVelocity);
        endPos.z -= PLAYER_FOOT_DEPTH;
        prev = start;
        f32 blockedLength = 1.0f;
        for (f32 elapsed = 0.0f; elapsed < g_targetArcDurations[i]; elapsed += TARGET_ARC_STEP) {
            EvaluateHermiteVectorSegment(g_targetArcDurations[i], MinF(g_targetArcDurations[i], elapsed + TARGET_ARC_STEP), 1.0f,
                                         &start, &launchVelocity, &endPos, &endVelocity, &cur, NULL, NULL);
            s32 spanCount = CollectSpansOfColliders(&prev, &cur, count, list, ARRAY_COUNT(spans), spans);
            for (s32 k = 0; k < spanCount; k++) {
                blockedLength += Vu0::Distance(spans[k].point[0], spans[k].point[1]);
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

// The cost of landing at a point for a guard nearby.
static inline f32 CostOfGuardNearby(Character* guard, const Vec4& point)
{
    // Where the guard's position would be if it stood there
    Vec4 at;
    if (guard->mesh.verts) {
        f32 drop = -guard->probeDepth - guard->mesh.verts[guard->probeIndex].z;
        Vu0::Q(at) = Vu0::MulAddX(Vu0::Q(point), Vu0::Q(g_unitZVector), Vu0::Scalar(drop));
    } else {
        at = point;
    }
    f32 dist = Vu0::ToFpuFloat(Vu0::Length(Vu0::Sub(Vu0::Q(guard->worldPos), Vu0::Q(at)))) - guard->outerRadius;
    return g_landingCrowdCostRange.Limit(g_landingCrowdCostCurve.Eval(dist));
}

// Returns the cost of landing on a candidate, 0 for a good place: the worst of having no floor, no headroom or
// no footing there and of having a guard nearby. *out takes the candidate, moved onto the floor, and *outTime
// how long to leap for.
f32 ScoreTargetCandidate(Player* self, TargetHit* candidate, s32 guardCount, Character** guards, TargetHit* out, f32* outTime)
{
    PushBackMemoryMark();
    Vec4 lo;
    Vec4 hi;
    Vec4 landing;
    ComputeTargetArc(self, candidate, TARGET_ARC_TRIAL_DURATION, NULL, &landing, NULL);
    f32 score = 0.0f;
    Vu0::Q(hi) = Vu0::Max(Vu0::Q(self->worldPos), Vu0::Q(landing));
    Vu0::Q(lo) = Vu0::Min(Vu0::Q(self->worldPos), Vu0::Q(landing));
    hi.z += LANDING_SEARCH_RISE;
    Vu0::Q(lo) = Vu0::Sub(Vu0::Q(lo), Vu0::Q(g_landingSearchMargin));
    Vu0::Q(hi) = Vu0::Add(Vu0::Q(hi), Vu0::Q(g_landingSearchMargin));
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
        top.z += LANDING_FLOOR_PROBE_ABOVE;
        bottom.z -= LANDING_FLOOR_PROBE_BELOW;
        if (!FindFirstColliderOnSegment(0, &top, &bottom, count, list, &span) || span.time[0] == 0.0f ||
            span.normal[0].z < FLOOR_MIN_NORMAL_Z) {
            score = MaxF(LANDING_COST_NO_FLOOR, score);
            // Bug: landing is PLAYER_FOOT_DEPTH above the point he would land on, and the leap to hit adds that again.
            hit.point = landing;
        } else {
            hit.point = span.point[0];
        }
        top = bottom = hit.point;
        top.z += LANDING_HEADROOM_TOP;
        bottom.z += LANDING_HEADROOM_BOTTOM;
        if (FindFirstColliderOnSegment(0, &top, &bottom, count, list, &span)) {
            score = MaxF(LANDING_COST_NO_HEADROOM, score);
        }
        for (u32 i = 0; i < ARRAY_COUNT(g_landingFootingOffsets); i++) {
            Vu0::Q(top) = Vu0::Q(bottom) = Vu0::Add(Vu0::Q(hit.point), Vu0::Q(g_landingFootingOffsets[i]));
            top.z += LANDING_FOOTING_PROBE_ABOVE;
            bottom.z -= LANDING_FOOTING_PROBE_BELOW;
            if (!FindFirstColliderOnSegment(0, &top, &bottom, count, list, &span)) {
                score = MaxF(LANDING_COST_NO_FOOTING, score);
                break;
            }
        }
    }
    // Bug: the point of a safe place that is an object is 0 (RecordPlayerSafePlace), so for it the guards near the
    // world's origin count, not those near the place.
    for (s32 i = 0; i < guardCount; i++) {
        score = MaxF(CostOfGuardNearby(guards[i], hit.point), score);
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

// Finds how far along a path the point nearest to Sly is, if its curve can tell.
static inline void FindDistanceAlongPath(Player* self, BaseObject* path, f32* distance)
{
    Vec4 playerInFrame;
    Vec4* point = &playerInFrame;
    TransformPointBetweenFrames(NULL, path->parent, &self->worldPos, point);
    PathCurve* curve = CurveOfPath(path);
    FIND_NEAREST_CURVE_POINT(curve, point, NULL, NULL, NULL, NULL, distance);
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
                candidate->curveDistance = 0.0f;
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
    s32 guardCount = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_AGENT, NULL,
                                          ARRAY_COUNT(guards), guards);
    PushBackMemoryMark();
    TargetHit* candidates = (TargetHit*)AllocateZeroedBackMemory(itemCount * sizeof(TargetHit));
    s32 candidateCount = ListTargetCandidates(self, itemCount, items, candidates);
    f32 best = F32_MAX;
    for (s32 i = 0; i < candidateCount; i++) {
        f32 score = ScoreTargetCandidate(self, &candidates[i], guardCount, guards, &hit, &arcTime);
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
        TargetHit* place = &self->safePlaces[i];
        if (!place->obj || IsObjectAttached(place->obj)) {
            f32 score = ScoreTargetCandidate(self, place, guardCount, guards, &hit, &arcTime);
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
        out->point.z -= PLAYER_FOOT_DEPTH;
        *outTime = DROP_IN_PLACE_DURATION;
    }
}

// Chooses the best of some objects to land on and how long to leap for, the nearest of the good ones first or,
// if they are all bad, one of Sly's safe places. With none of either he drops straight down.
void ChooseBestTargetCandidate(Player* self, s32 itemCount, BaseObject** items, TargetHit* out, f32* outTime)
{
    SearchTargetCandidates(self, itemCount, items, out, outTime);
    PopBackMemoryMark();
}

// Moves one of the safe places up to second; those between move down.
static inline void MoveSafePlaceToSecond(Player* self, s32 i)
{
    TargetHit saved = self->safePlaces[i];
    MoveMemory(&self->safePlaces[2], &self->safePlaces[1], (i - 1) * sizeof(TargetHit));
    self->safePlaces[1] = saved;
}

// Makes room for a new place at the head of the list and clears it; when the list is full the last one goes.
static inline void MakeRoomForSafePlace(Player* self)
{
    if (self->safePlaceCount < ARRAY_COUNT(self->safePlaces)) {
        self->safePlaceCount++;
    }
    MoveMemory(&self->safePlaces[1], &self->safePlaces[0], self->safePlaceCount * sizeof(TargetHit) - sizeof(TargetHit));
    FillMemory(&self->safePlaces[0], 0, sizeof(TargetHit));
}

// Keeps the safe places Sly stood on last, the current one first: a point on the ground, or a place on what he
// swings, climbs, slides, balances or sneaks on. Nothing is kept while he is in the air, hurt, on a ledge, at the
// vault or moved by a script, or on what the level marks as unsafe.
void RecordPlayerSafePlace(Player* self)
{
    Vec4 pos = g_zeroVector;
    BaseObject* obj = NULL;
    f32 curveDistance = 0.0f;
    switch (self->state) {
    case PLAYER_STATE_SWING:
        if (self->swingHook->isUnsafePlace) {
            return;
        }
        obj = self->swingHook;
        break;
    case PLAYER_STATE_CONTEXT:
        switch (self->contextMode) {
        case PLAYER_CONTEXT_MODE_RAIL: {
            Rail* rail = self->rail;
            if (rail->isUnsafePlace) {
                return;
            }
            obj = rail;
            curveDistance = self->railDistance;
            break;
        }
        case PLAYER_CONTEXT_MODE_SPIRE: {
            SpirePoint* spire = self->spire;
            if (spire->isUnsafePlace) {
                return;
            }
            obj = spire;
            break;
        }
        case PLAYER_CONTEXT_MODE_SNEAK: {
            SneakCurve* curve = self->sneakCurve;
            if (curve) {
                if (curve->isUnsafePlace) {
                    return;
                }
                obj = curve;
                curveDistance = self->sneakCurvePos;
            } else {
                if (self->sneakPoint->isUnsafePlace) {
                    return;
                }
                obj = self->sneakPoint;
                Vec4 center;
                ConvertPositionToWorld(self->sneakPoint, &center);
                curveDistance = GetHeadingBetween(center, self->worldPos) * self->sneakPoint->circleRadius;
            }
            break;
        }
        case PLAYER_CONTEXT_MODE_VAULT:
            return;
        default:
            // On the ground, as in the states below.
            if (self->groundContact == 0
                || (self->groundContactPart && self->groundContactPart->unsafePlace)) {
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
            || (self->groundContactPart && self->groundContactPart->unsafePlace)) {
            return;
        }
        pos = self->groundContactPoint;
        break;
    case PLAYER_STATE_CLIMB: {
        Climbable* climbable = self->climbable;
        if (climbable->isUnsafePlace) {
            return;
        }
        curveDistance = self->climbPos;
        obj = climbable;
        break;
    }
    }
    // If he is back at one of the places before the current one, that entry moves up to second, so that going back
    // and forth does not fill the list; otherwise the place he was at becomes the second
    s32 i;
    for (i = 1; i < self->safePlaceCount; i++) {
        TargetHit* place = &self->safePlaces[i];
        s32 isSamePlace = obj == place->obj && Vu0::Distance(pos, place->point) < SAFE_PLACE_RADIUS
            && fabsf(curveDistance - place->curveDistance) < SAFE_PLACE_RADIUS;
        if (isSamePlace) {
            if (i != 1) {
                MoveSafePlaceToSecond(self, i);
            }
            break;
        }
    }
    if (i >= self->safePlaceCount) {
        MakeRoomForSafePlace(self);
    }
    self->safePlaces[0].obj = obj;
    self->safePlaces[0].point = pos;
    self->safePlaces[0].curveDistance = curveDistance;
    self->safePlaces[0].time = g_gameClock.time;
}
