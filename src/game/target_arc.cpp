// SPDX-License-Identifier: CC0-1.0
// The player's leaps to a target, 0x1782C0 to 0x1793C0 (its .rodata from 0x24AFA0, its .data from
// 0x2639C0 to 0x263AC0; no .bss of its own): the arc that carries the player to a target
// (ComputeTargetArc), the toss along it (TossPlayerAtTarget), the choice of its flight time, the
// scoring and choice of a landing target, and the memo of places Sly stood that the choice falls
// back on. Its .rodata provably starts a file: ChooseTargetArcTime's FLT_MAX lies on 16 at
// 0x24AFA0, 12 zero bytes after the jump table of player.cpp's GetPlayerInteractFlags (0x24AF50 to
// 0x24AF94), and one file's literals and jump tables leave no gap of their own (a float literal is
// aligned to 4), so those bytes are the linker's padding before a new file's .rodata, as before
// UpdateChickenFleeGoal's FLT_MAX at 0x249EF0 (chicken_hunt.cpp). ChooseBestTargetCandidate's
// FLT_MAX (0x24AFA4) and RecordPlayerTargetMemo's jump table (0x24AFB0) follow it. Its start in the
// code is a choice: the .rodata puts it after GetPlayerInteractFlags (0x177EE0) and at or before
// ChooseTargetArcTime (0x178678); the functions between read no .rodata of either file, and the
// .data allows every function start of that range (this file's .data would start at 0x2639C0, on
// 16, for a cut up to ComputeTargetArc, and at g_targetArcDurations, 0x2639E8, an array on 8, for a
// later one). The cut is at ComputeTargetArc, where the role changes: the functions before it are
// class 0x07's methods (ReceivePlayerNode, SetPlayerPosition, RegisterPlayer;
// matching/config/us/methods.tsv) and the player's activation queue, followed by a linker remnant
// (func_001782A8, a stripped vector function's tail, not an inline function emitted at the end of a
// file) that ends player.cpp as remnants end effect.cpp and guard_squad.cpp; from it on, every
// function computes, times, scores or chooses a leap to a target, none is a class method, and
// ComputeTargetArc's end offset at 0x2639C0, on 16, starts this file's .data. Its name is ours,
// after ComputeTargetArc, which every other function here reaches and which player_request.cpp also
// uses for the player's ordinary leaps to a target, so the file is more than the toss to safety.
#include "common.h"
#include "class_id.h"
#include "game_clock.h"
#include "asm_functions.h"
#include "globals.h"
#include "switched_collider.h"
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
#include "functions/player_path.h"
#include "functions/target_vector.h"
#include "functions/target_lists.h"
#include "functions/world.h"

struct TargetArcSource {
    BaseObject* target;
    f32 curveDistance;      // 0x04: the distance along the target's curve (TargetCandidate's)
    u8 pad08[8];
    Vec4 point;             // 0x10: the point the arc goes to when there is no target
};

// A target the player may aim at: two quads (ScoreTargetCandidate's hit, ChooseBestTargetCandidate's
// result, the pair the player keeps at 0x2B70).
struct TargetHit {
    union {
        Vec4 objectQuad;    // 0x00
        void* obj;          // 0x00: the object aimed at, none for a point on the ground (ScoreTargetCandidate)
    };
    Vec4 point;             // 0x10
};

// Other files' functions.
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
void SortElements(void* base, u32 n, u32 size, s32 (*compare)(const void* x, const void* y));

// This file's functions, called before their definitions.
void ChooseBestTargetCandidate(Player* self, s32 itemCount, BaseObject** items, TargetHit* out, f32* outTime);

Vec4 g_targetArcEndOffset = { 0.0f, 0.0f, 75.0f, 0.0f };
Vec4 g_hookArcEndOffset = { 0.0f, 0.0f, -225.0f, 0.0f };
f32 g_targetVectorArcBackOffset[2] = { -75.0f, 0.0f };
f32 g_targetArcDurations[10] = { 0.699999988f, 0.800000012f, 0.899999976f, 1.0f, 1.20000005f, 1.39999998f, 1.60000002f, 1.79999995f, 2.0f, 0.0f };
Vec4 g_hitRingOffsets[8] = { { 40.0f, 0.0f, 0.0f, 0.0f }, { 28.2999992f, 28.2999992f, 0.0f, 0.0f }, { 0.0f, 40.0f, 0.0f, 0.0f }, { -28.2999992f, 28.2999992f, 0.0f, 0.0f }, { -40.0f, 0.0f, 0.0f, 0.0f }, { -28.2999992f, -28.2999992f, 0.0f, 0.0f }, { 0.0f, -40.0f, 0.0f, 0.0f }, { 28.2999992f, -28.2999992f, 0.0f, 0.0f } };
f32 g_searchBoxMargin[4] = { 200.0f, 200.0f, 200.0f, 0.0f };
f32 g_landingCrowdCostCurve[4] = { 400.0f, -1.0f, 0.0f, 0.0f };
f32 g_landingCrowdCostRange[4] = { 0.0f, 1000.0f, 0.0f, 0.0f };

// The arc that carries the player to a target in dt seconds under gravity: the end point (by the
// target's class: hook, path, curve, point or plain object, or a bare point), the launch velocity,
// and the velocity at the end, each written when asked for.
void ComputeTargetArc(Player* self, TargetArcSource* src, f32 dt, Vec4* vel, Vec4* pos, Vec4* acc)
{
    Vec4 endPos;
    Vec4 launchVelocity;
    Vec4 endMotion;
    Vec4 endOffset = g_targetArcEndOffset;
    BaseObject* parent;
    if (src->target != 0) {
        parent = src->target->parent;
        if (IsObjectOfKind(src->target, CLASS_HOOK_SPOT)) {
            endPos = ((TransformObject*)src->target)->pos;
            endOffset = g_hookArcEndOffset;
        } else if (IsObjectOfKind(src->target, CLASS_TARGET_VECTOR)) {
            TargetVector* obj = (TargetVector*)src->target;
            PathCurve* shape = obj->curve;
            if (shape->vt->sampleAtLength != 0) {
                shape->vt->sampleAtLength(shape, src->curveDistance, &endPos, 0);
            }
            Mat3 frame;
            ComputeClimbFrameAt(self, obj, &frame, src->curveDistance);
            Vu0::Q(endOffset) = Vu0::MulX(Vu0::Q(frame.r[0]), Vu0::ScalarAt(g_targetVectorArcBackOffset[0]));
        } else if (IsObjectOfKind(src->target, CLASS_TARGET_CURVE)) {
            PlaceOnTargetCurve((TargetCurve*)src->target, &endPos, 0, src->curveDistance);
            TransformPointBetweenFrames(0, (PlacedObject*)parent, &endPos, &endPos);
        } else if (IsObjectOfKind(src->target, CLASS_TARGET_POINT)) {
            PlaceOnTargetPoint((TargetPoint*)src->target, &endPos, 0, src->curveDistance);
            TransformPointBetweenFrames(0, (PlacedObject*)parent, &endPos, &endPos);
        } else if (IsObjectOfKind(src->target, CLASS_PATH_CURVE_OBJECT)) {
            PathCurve* shape = ((PathCurveObject*)src->target)->curve;
            if (shape->vt->sampleAtLength != 0) {
                shape->vt->sampleAtLength(shape, src->curveDistance, &endPos, 0);
            }
        } else if (IsObjectOfKind(src->target, CLASS_POINT_OBJECT)) {
            endPos = ((TransformObject*)src->target)->pos;
        } else {
            endPos = g_zeroVector;
        }
    } else {
        parent = 0;
        endPos = src->point;
    }
    // Follow the target's motion over dt, then solve the launch for the offset end point.
    endMotion = g_zeroVector;
    TransformPointAtTime((PlacedObject*)parent, 0, dt, &endPos, 0, &endMotion, 0);
    u128 end = Vu0::Add(Vu0::Q(endPos), Vu0::Q(endOffset));
    u128 launch = Vu0::DivX(Vu0::Sub(end, Vu0::Q(self->worldPos)), Vu0::Scalar(dt));
    launch = Vu0::MulAddX(launch, Vu0::Q(self->gravity), Vu0::Scalar(dt * -0.5f));
    Vu0::Q(endPos) = end;
    Vu0::Q(launchVelocity) = launch;
    Vu0::Q(endMotion) = Vu0::MulAddX(launch, Vu0::Q(self->gravity), Vu0::Scalar(dt));
    if (vel != 0) {
        Vu0::Q(*vel) = launch;
    }
    if (pos != 0) {
        *pos = endPos;
    }
    if (acc != 0) {
        *acc = endMotion;
    }
}

// The player's own pose source (selfPoseSource) as a jump at a target uses it: when it lands and
// the two ends of its arc (TossPlayerAtTarget).
struct TargetLaunch {
    u8 pad0[0x18];
    f32 landTime;           // 0x18: the game time it lands
    u8 pad1[0x20 - 0x1C];
    Vec4 arcEnd;            // 0x20
    Vec4 arcEndMotion;      // 0x30
};

// Starts the player's leap at a target over duration seconds: when target is null the best
// candidate is chosen first (ChooseBestTargetCandidate). Computes the arc, records the landing time and the arc's ends
// in the pose record, gives the player the launch velocity, keeps the target's quads and enters
// PLAYER_SUBSTATE_TOSSED_TO_SAFETY.
void TossPlayerAtTarget(Player* self, TargetHit* target, f32 duration)
{
    Vec4 endPos;
    Vec4 velocity;
    Vec4 endMotion;
    TargetHit chosen;
    f32 time = duration;
    if (target == 0) {
        ChooseBestTargetCandidate(self, 0, 0, &chosen, &time);
        target = &chosen;
    }
    ComputeTargetArc(self, (TargetArcSource*)target, time, &velocity, &endPos, &endMotion);
    ((TargetLaunch*)self->selfPoseSource)->landTime = g_gameClock.time + time;
    ((TargetLaunch*)self->selfPoseSource)->arcEnd = endPos;
    ((TargetLaunch*)self->selfPoseSource)->arcEndMotion = endMotion;
    self->desc02()->setVelocity(self, &velocity);
    self->contactQuads[0] = target->objectQuad;
    self->contactQuads[1] = target->point;

    SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_TOSSED_TO_SAFETY);
}

// Picks the flight time of a leap to the target: for each of nine durations in g_targetArcDurations
// it samples the arc in quarter-second steps, adds up the length of collider spans the arc passes
// through, and scores that total times the arc's launch strength. The duration with the lowest
// score is written to *out.
void ChooseTargetArcTime(PlacedObject* self, void* target, s32 count, Collider** list, f32* out)
{
    Vec4 start;
    Vec4 endPos;
    Vec4 launch;
    Vec4 endMotion;
    Vec4 cur;
    Vec4 prev;
    ColliderSpan spans[8];
    f32 bestTime = F32_MAX;
    f32 bestScore = bestTime;
    start = self->worldPos;
    start.z = start.z - 75.0f;
    for (u32 i = 0; i < 9; i++) {
        ComputeTargetArc((Player*)self, (TargetArcSource*)target, g_targetArcDurations[i], &launch, &endPos, &endMotion);
        endPos.z = endPos.z - 75.0f;
        prev = start;
        f32 total = 1.0f;
        for (f32 elapsed = 0.0f; elapsed < g_targetArcDurations[i]; elapsed += 0.25f) {
            EvaluateHermiteVectorSegment(g_targetArcDurations[i], g_targetArcDurations[i] <? (elapsed + 0.25f), 1.0f, &start, &launch, &endPos, &endMotion, &cur, 0, 0);
            s32 spanCount = CollectSpansFromList(&prev, &cur, count, list, 8, spans);
            for (s32 k = 0; k < spanCount; k++) {
                total += Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(spans[k].q[0]), Vu0::Q(spans[k].q[1]))));
            }
            prev = cur;
        }
        f32 score = total * Vu0::ToFloat(Vu0::Length(Vu0::Q(launch)));
        if (score < bestScore) {
            bestScore = score;
            bestTime = g_targetArcDurations[i];
        }
    }
    *out = bestTime;
}

// Scores a leap target candidate, 0 being a clean one: adds penalties when the landing point has no
// floor (2000), has an obstacle above it (2000) or lacks floor around it (1500), and a cost from
// the distance of each listed object to the landing point. Gives back the score, with the hit (its
// landing point) in *out and the arc time from ChooseTargetArcTime in *outTime.
f32 ScoreTargetCandidate(Player* self, TargetHit* cand, s32 objectCount, TurningCollider** objects, TargetHit* out, f32* outTime)
{
    typedef Vu0::Vec Vec;
    // The colliders around the path from Sly to the landing point.
    f32 sevenTenths = 0.7f;
    PushBackMemoryMark();
    Vec4 lo;
    Vec4 hi;
    Vec4 landing;
    ComputeTargetArc(self, (TargetArcSource*)cand, sevenTenths, 0, &landing, 0);
    f32 score = 0.0f;
    Vu0::Q(hi) = Vu0::Max(Vec::Of(self->worldPos), Vec::Of(landing)).q;
    Vu0::Q(lo) = Vu0::Min(Vec::Of(self->worldPos), Vec::Of(landing)).q;
    hi.z = hi.z + 200.0f;
    Vu0::Q(lo) = Vu0::Sub(Vec::Of(lo), Vec::Of(g_searchBoxMargin)).q;
    Vu0::Q(hi) = Vu0::Add(Vec::Of(hi), Vec::Of(g_searchBoxMargin)).q;
    s32 count;
    Collider** list;
    GatherCollidersInBox(self->world, self, &lo, &hi, 0, 0, &count, &list);
    TargetHit hit = *cand;
    if (cand->obj == 0) {
        // A bare place: drop to the floor under it, then check head room and footing around it.
        Vec4 top;
        Vec4 bottom;
        ColliderSpan span;
        top = bottom = landing;
        top.z = top.z + 125.0f;
        bottom.z = bottom.z - 175.0f;
        if (FindNearestSpanObject(0, &top, &bottom, count, list, &span) == 0 || span.time[0] == score ||
            span.q[2].z < sevenTenths) {
            f32 penalty = 2000.0f;
            score = penalty >? score;
            hit.point = landing;
        } else {
            hit.point = span.q[0];
        }
        top = bottom = hit.point;
        top.z = top.z + 180.0f;
        bottom.z = bottom.z + 5.0f;
        if (FindNearestSpanObject(0, &top, &bottom, count, list, &span)) {
            f32 penalty = 2000.0f;
            score = penalty >? score;
        }
        for (u32 i = 0; i < 8; i++) {
            Vu0::Q(top) = Vu0::Q(bottom) = Vu0::Add(Vec::Of(hit.point), Vec::Of(g_hitRingOffsets[i])).q;
            top.z = top.z + 50.0f;
            bottom.z = bottom.z - 30.0f;
            if (FindNearestSpanObject(0, &top, &bottom, count, list, &span) == 0) {
                f32 penalty = 1500.0f;
                score = penalty >? score;
                break;
            }
        }
    }
    // A cost for landing close to one of the nearby objects of id 5 [inference: the guards].
    for (s32 j = 0; j < objectCount; j++) {
        TurningCollider* object = objects[j];
        Vec4 at;
        if (object->mesh.verts != 0) {
            f32 drop = -object->probeDepth - object->mesh.verts[object->probeIndex].z;
            Vu0::Q(at) = Vu0::MulAddX(Vec::Of(hit.point), Vec::Of(g_unitZVector), Vec::Scalar(drop)).q;
        } else {
            at = hit.point;
        }
        f32 dist = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vec::Of(object->worldPos), Vec::Of(at))).q) - object->outerRadius;
        f32 cost = g_landingCrowdCostCurve[0] + dist * (g_landingCrowdCostCurve[1] + dist * g_landingCrowdCostCurve[2]);
        f32 costLo = g_landingCrowdCostRange[0];
        f32 costHi = g_landingCrowdCostRange[1];
        if (cost < costLo) {
            cost = costLo;
        } else if (costHi < cost) {
            cost = costHi;
        }
        score = cost >? score;
    }
    f32 time;
    ChooseTargetArcTime(self, &hit, count, list, &time);
    PopBackMemoryMark();
    *out = hit;
    *outTime = time;
    return score;
}

// A 0x20-byte candidate, laid out like a TargetHit: an object, its distance along its curve
// (CLASS_PATH_CURVE_OBJECT) and the point ComputeTargetArc gives.
struct TargetCandidate {
    BaseObject* node;       // 0x00
    f32 curveDistance;      // 0x04: the distance along the object's curve
    u8 pad08[8];
    Vec4 point;             // 0x10: the point ComputeTargetArc gives
};

// A sort comparator for target candidates: -1 when a's point is nearer to the player than b's,
// else 1.
s32 CompareDistanceFromPlayer(TargetCandidate* a, TargetCandidate* b)
{
    u128 player = Vu0::Q(g_player->worldPos);
    f32 da = Vu0::ToFloat(Vu0::SelfLength(Vu0::Sub(Vu0::Q(a->point), player)));
    f32 db = Vu0::ToFloat(Vu0::SelfLength(Vu0::Sub(Vu0::Q(b->point), player)));
    return da < db ? -1 : 1;
}

// Chooses the player's leap target among the n objects in items: builds a candidate for each
// attached one, sorts them by distance from the player and scores them with ScoreTargetCandidate,
// stopping at a score of 0. If the best is over 1000 it also tries the remembered places of the
// memo. With no candidate at all it gives a point 75 below the player and time 0.75.
void ChooseBestTargetCandidate(Player* self, s32 itemCount, BaseObject** items, TargetHit* out, f32* outTime)
{
    TurningCollider* nearby[0x20];
    TargetHit hit;
    Vec4 playerInFrame;
    f32 arcTime;
    f32 score;
    s32 nearbyCount;
    TargetCandidate* candidates;
    f32 best;
    s32 candidateCount = 0;

    // Candidates from the given objects, nearest first; the first clean one wins.
    nearbyCount = GatherObjectsById(self->world, OBJECT_SEARCH_WORLD, 8, 0, 0x20, (PlacedObject**)nearby);
    PushBackMemoryMark();
    candidates = (TargetCandidate*)AllocateZeroedBackMemory(itemCount * sizeof(TargetCandidate));
    for (s32 i = 0; i < itemCount; i++) {
        BaseObject* node = items[i];
        if (IsObjectAttached(node) != 0) {
            TargetCandidate* candidate = candidates + candidateCount;
            candidateCount++;
            candidate->node = node;
            if (IsObjectOfKind(node, CLASS_PATH_CURVE_OBJECT) != 0) {
                TransformPointBetweenFrames(0, (PlacedObject*)node->parent, &self->worldPos, &playerInFrame);
                PathCurve* curve = ((PathCurveObject*)node)->curve;
                if (curve->vt->findNearestPoint != 0) {
                    curve->vt->findNearestPoint(curve, &playerInFrame, 0, 0, 0, 0, &candidate->curveDistance);
                }
            } else {
                candidate->curveDistance = 0;
            }
            ComputeTargetArc(self, (TargetArcSource*)candidate, 0.7f, 0, &candidate->point, 0);
        }
    }
    SortElements(candidates, candidateCount, sizeof(TargetCandidate), (s32 (*)(const void*, const void*))CompareDistanceFromPlayer);
    best = F32_MAX;
    for (s32 i = 0; i < candidateCount; i++) {
        score = ScoreTargetCandidate(self, (TargetHit*)&candidates[i], nearbyCount, nearby, &hit, &arcTime);
        if (score < best) {
            best = score;
            *out = hit;
            *outTime = arcTime;
            if (best == 0.0f)
                goto done;
        }
    }
    // Nothing good: try the places Sly stood recently.
    if (best <= 1000.0f)
        goto done;
    for (s32 i = 0; i < self->targetMemoCount; i++) {
        TargetMemo* memo = &self->targetMemo[i];
        if (memo->key == 0 || IsObjectAttached(memo->key) != 0) {
            score = ScoreTargetCandidate(self, (TargetHit*)memo, nearbyCount, nearby, &hit, &arcTime);
            if (score < best) {
                best = score;
                *out = hit;
                *outTime = arcTime;
                if (best == 0.0f)
                    goto done;
            }
        }
    }
    // Still nothing: drop straight down.
    if (best == F32_MAX) {
        FillMemory(out, 0, sizeof(TargetHit));
        out->obj = 0;
        out->point = self->worldPos;
        out->point.z -= 75.0f;
        *outTime = 0.75f;
    }
done:
    PopBackMemoryMark();
}

// Keeps the player's memo of places it has stood (up to 32 entries of key object, position or
// distance along it, and time). Each frame it makes the entry for the current place (the object the
// state is bound to, the path position or the ground contact; some states record nothing), moves an
// existing entry within 50 units to the front, or inserts a new one.
void RecordPlayerTargetMemo(Player* self)
{
    Vec4 pos = g_zeroVector;
    TargetMemo saved;
    void* key = 0;
    f32 along = 0.0f;
    // Where Sly is now: the object he holds or rides, a distance along it, or the ground point.
    switch (self->state) {
    case PLAYER_STATE_SWING: {
        HookSpot* object = self->boundObject;
        if (object->skipsTargetMemo != 0) {
            return;
        }
        key = object;
        break;
    }
    case PLAYER_STATE_CONTEXT:
        switch (self->contextMode) {
        case PLAYER_CONTEXT_MODE_RAIL: {
            Rail* object = self->targetTrack;
            if (object->skipsTargetMemo != 0) {
                return;
            }
            key = object;
            along = self->trackDistance;
            break;
        }
        case PLAYER_CONTEXT_MODE_SPIRE: {
            ListedPointObject* object = self->targetNode;
            if (object->skipsTargetMemo != 0) {
                return;
            }
            key = object;
            break;
        }
        case PLAYER_CONTEXT_MODE_SNEAK: {
            TargetCurve* curve = self->targetCurve;
            if (curve != 0) {
                if (curve->skipsTargetMemo != 0) {
                    return;
                }
                key = curve;
                along = self->targetCurvePos;
            } else {
                TargetPoint* point = self->targetPoint;
                if (point->skipsTargetMemo != 0) {
                    return;
                }
                key = point;
                ConvertPositionToWorld(point, (Vec4*)&saved);
                Vu0::Q(saved.pos) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(*(Vec4*)&saved));
                along = ArctangentOfRatio(saved.pos.y, saved.pos.x) * self->targetPoint->circleRadius;
            }
            break;
        }
        case PLAYER_CONTEXT_MODE_VAULT:
            return;
        default:
            goto probe;
        }
        break;
    case PLAYER_STATE_AIR:
    case PLAYER_STATE_HURT:
    case PLAYER_STATE_LEDGE_HANG:
    case PLAYER_STATE_SCRIPTED:
        return;
    case PLAYER_STATE_STAND:
    case PLAYER_STATE_RUN:
    case PLAYER_STATE_WALK_EIGHT_WAY:
    case PLAYER_STATE_KEY_SCENE:
    case PLAYER_STATE_DIVE:
    case PLAYER_STATE_BINOCUCOM:
    case PLAYER_STATE_ROLL:
    case PLAYER_STATE_DECOY:
    case PLAYER_STATE_STUN:
    case PLAYER_STATE_MINE:
    probe:
        if (self->groundContact == 0) {
            return;
        }
        if (self->groundContactPart == 0) {
            pos = self->groundContactPoint;
        } else {
            if ((((Collider*)self->groundContactPart)->colliderFlags & COLLIDER_FLAG_SKIPS_TARGET_MEMO) != 0) {
                return;
            }
            pos = self->groundContactPoint;
        }
        break;
    case PLAYER_STATE_CLIMB: {
        TargetVector* object = self->aimCurve;
        if (object->skipsTargetMemo != 0) {
            return;
        }
        along = self->pathPos;
        key = object;
        break;
    }
    default:
        break;
    }
    // An entry for the same place moves up to just behind the front; otherwise the list shifts
    // down to make room. The front entry becomes the current place.
    s32 i;
    for (i = 1; i < self->targetMemoCount; i++) {
        TargetMemo* entry = &self->targetMemo[i];
        s32 match = 0;
        if (key == entry->key) {
            if (Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(pos), Vu0::Q(entry->pos)))) < 50.0f) {
                if (__builtin_fabsf(along - entry->along) < 50.0f) {
                    match = 1;
                }
            }
        }
        if (match) {
            if (i != 1) {
                saved = *entry;
                MoveMemory(&self->targetMemo[2], &self->targetMemo[1], (i - 1) * sizeof(TargetMemo));
                self->targetMemo[1] = saved;
            }
            break;
        }
    }
    if (i >= self->targetMemoCount) {
        if ((u32)self->targetMemoCount < sizeof(self->targetMemo) / sizeof(self->targetMemo[0])) {
            self->targetMemoCount++;
        }
        MoveMemory(&self->targetMemo[1], &self->targetMemo[0], self->targetMemoCount * sizeof(TargetMemo) - sizeof(TargetMemo));
        FillMemory(&self->targetMemo[0], 0, sizeof(TargetMemo));
    }
    self->targetMemo[0].key = (BaseObject*)key;
    self->targetMemo[0].pos = pos;
    self->targetMemo[0].along = along;
    self->targetMemo[0].time = g_gameClock.time;
}
