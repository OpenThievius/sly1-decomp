// SPDX-License-Identifier: CC0-1.0
// The player in the air (PLAYER_STATE_AIR): jumps, falls, leaps and the air attacks, with the ledges he can
// grab, and the points he leaps to by himself.
#include "common.h"
#include "class_id.h"
#include "game_clock.h"
#include "attack_kind.h"
#include "player_state.h"
#include "pad_record.h"
#include "point_object.h"
#include "collider.h"
#include "shapes.h"
#include "controllable.h"
#include "mesh_hit_entry.h"
#include "placed_object.h"
#include "fpu.h"
#include "vu0.h"
#include "object_event.h"
#include "list_iter.h"
#include "list_walk.h"
#include "transform_object.h"
#include "functions/active_set_solver.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/game_progress.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_leap.h"
#include "functions/player_target.h"
#include "functions/climbable.h"
#include "functions/object_list.h"
#include "functions/sneak_targets.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/world_contacts.h"
#include "functions/switch.h"
#include "pose_source.h"
#include "animation.h"
#include "mesh_collision.h"
#include "barrel.h"
#include "path_curve_object.h"
#include "functions/curve_segment.h"
#include "functions/heap.h"
#include "functions/aim_spot.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/pad_input.h"
#include "functions/player_air.h"
#include "functions/character.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "normalize.h"
#include "level_data_ids.h"

// How the stick steers him in the air, and the speeds of the jumps.
f32 g_jumpSubStateDuration = 0.15f;
f32 g_airFaceVelocitySpeed = 300.0f;
f32 g_airAccelGain = 2.5f;
f32 g_airBrakeGain = 3.5f;
f32 g_airSideGain = 2.5f;
f32 g_jumpAirAccelGain = 60.0f;
f32 g_jumpAirBrakeGain = 20.0f;
f32 g_jumpAirSideGain = 10.0f;
f32 g_jumpStickFullWindow = 0.07f;
f32 g_jumpStickTapDuration = 0.3f;
f32 g_airFallSpeedLimit = -750.0f;
f32 g_airFallLimitGain = 5.0f;
f32 g_holdJumpRiseSpeed = 700.0f;
f32 g_jumpApexHeight = 245.0f;
f32 g_highJumpRiseSpeed = 900.0f;
f32 g_ledgeJumpRiseSpeed = 800.0f;
f32 g_launchedVelocityGain[] = { 0.0f, 5.0f, 0.0f };
f32 g_diveCollectionVelocityGain[] = { 0.0f, 10.0f, 0.0f };
f32 g_doubleJumpLeapDelay[] = { 0.4f, 0.0f, 0.0f };
// The segments IsLedgeUsable probes with, two ends each, x pointing away from the ledge: down in front of
// it, over it, and down through a half circle of places to stand behind it.
Vec4 g_ledgeProbeSegments[] = {
    { 50.0f, 0.0f, 75.0f, 0.0f },
    { 50.0f, 0.0f, -150.0f, 0.0f },
    { 50.0f, 0.0f, 75.0f, 0.0f },
    { -60.0f, 0.0f, 75.0f, 0.0f },
    { -60.0f, 0.0f, 75.0f, 0.0f },
    { -60.0f, 0.0f, -50.0f, 0.0f },
    { -57.96f, 15.53f, 75.0f, 0.0f },
    { -57.96f, 15.53f, -50.0f, 0.0f },
    { -51.96f, 30.0f, 75.0f, 0.0f },
    { -51.96f, 30.0f, -50.0f, 0.0f },
    { -42.43f, 42.43f, 75.0f, 0.0f },
    { -42.43f, 42.43f, -50.0f, 0.0f },
    { -30.0f, 51.96f, 75.0f, 0.0f },
    { -30.0f, 51.96f, -50.0f, 0.0f },
    { -57.96f, -15.53f, 75.0f, 0.0f },
    { -57.96f, -15.53f, -50.0f, 0.0f },
    { -51.96f, -30.0f, 75.0f, 0.0f },
    { -51.96f, -30.0f, -50.0f, 0.0f },
    { -42.43f, -42.43f, 75.0f, 0.0f },
    { -42.43f, -42.43f, -50.0f, 0.0f },
    { -30.0f, -51.96f, 75.0f, 0.0f },
    { -30.0f, -51.96f, -50.0f, 0.0f },
};
f32 g_ledgeClearanceBack = 60.0f;
f32 g_ledgeClearanceHeight = 70.0f;
f32 g_diveLandingRadius = 300.0f;
f32 g_diveLandingCoinRadius = 500.0f;
f32 g_diveLandingPushSpeed = 1000.0f;
f32 g_diveLandingStrengthPerMass = 3000.0f;
ValueRange g_diveLandingHeightBand = { -150.0f, 150.0f };
f32 g_jumpAttackLandDelay = 0.35f;
f32 g_diveLandingDelay = 0.35f;
f32 g_leapMaxVelocityChange = 10000.0f;
f32 g_leapLaunchRiseCurve[] = { 682.0f, 0.5f, 0.0f };
f32 g_leapLaunchRiseRange[] = { -F32_MAX, 682.0f, 0.0f, 0.0f };
f32 g_doubleJumpRiseCurve[] = { 682.0f, 1.0f, 0.0f };
f32 g_doubleJumpRiseRange[] = { -F32_MAX, 682.0f };
ObjectList g_leapTargetPointList = {NULL};

#define AIR_MIN_STICK_LEVEL 0.0001f  // a stick level above it steers
// The leaps ControlPlayerInAir makes by itself.
#define LEAP_SEARCH_RADIUS 600.0f    // on the ground plane
#define LEAP_MAX_COST 1500.0f        // the worst ScorePlayerLanding score taken
#define LEAP_LOOKAHEAD_TIME 0.25f    // how far ahead Sly's own motion is followed

// Steers the player in the air each frame, by sub-state.
void StepPlayerInAir(Player* self)
{
    Vec4 work;
    Vec4 wanted;
    TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnRamp);
    switch (self->subState) {
    case PLAYER_SUBSTATE_LAUNCHED:
        if (self->stickLevel > AIR_MIN_STICK_LEVEL) {
            ComputePolarOffset(&work, self->stickHeading, self->stickLevel * self->airSteerSpeed, 0.0f);
            Vu0::Q(wanted) = Vu0::Add(Vu0::Q(self->steerDirection), Vu0::Q(work));
            wanted.z = self->velocity.z;
            SteerColliderTowardPosition(self, NULL, NULL, &wanted, g_launchedVelocityGain, g_gameClock.dt);
        }
        break;
    // Dive Collection: he floats against gravity until the lift marker, and holds still until the rest
    // marker.
    case PLAYER_SUBSTATE_DIVE_COLLECTION: {
        f32 restUntil = GetAnimationMarkerTime(self->diveCollectionAnim, DIVE_MARKER_REST);
        f32 liftUntil = GetAnimationMarkerTime(self->diveCollectionAnim, DIVE_MARKER_LIFT);
        if (self->stateAnimPlayer->time < liftUntil) {
            Vu0::Q(work) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Scalar(-1.0f));
            AddColliderForce(self, &work);
        }
        if (self->stateAnimPlayer->time < restUntil) {
            wanted = g_zeroVector;
        } else {
            Vu0::Q(wanted) = Vu0::FromFloats(0.0f, 0.0f, self->velocity.z);
        }
        SteerColliderTowardPosition(self, NULL, NULL, &wanted, g_diveCollectionVelocityGain, g_gameClock.dt);
        break;
    }
    // The leaps are flown by landingPoseSource.
    case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
    case PLAYER_SUBSTATE_LEAP_TO_TARGET:
    case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
    case PLAYER_SUBSTATE_LEAP_TO_RAIL:
    case PLAYER_SUBSTATE_LEAP_TO_CURVE:
    case PLAYER_SUBSTATE_LEAP_TO_POINT:
    case PLAYER_SUBSTATE_LEAP_TO_HOOK:
    case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
        break;
    // Jump or fall: steer along and across the way he moves, and hold the fall to a top speed.
    default: {
        if (self->commandQueue) {
            break;
        }
        Vec4 force;
        Mat3 basis;
        Vec4 worldForce;
        work = self->velocity;
        work.z = 0.0f;
        const u128& fallback = Vu0::Q(g_unitXVector);
        Vu0::Vec horizontal = Vu0::Vec::Of(work);
        Vu0::Vec lengthVec = Vu0::Length(horizontal);
        if (Vu0::ToFloat(lengthVec) < 0.0001f) {
            Vu0::Set(work, fallback);
        } else {
            Vu0::Set(work, Vu0::DivX(horizontal, lengthVec).q);
        }
        f32 len = Vu0::ToFloat(lengthVec);
        BuildBasisFromX(&work, &basis);
        Vu0::Q(wanted) = Vu0::RotateTransposed(basis, Vu0::Q(self->steerDirection));
        f32 alongGain;
        f32 sideGain;
        if (self->subState == PLAYER_SUBSTATE_JUMP) {
            alongGain = wanted.x < len ? g_jumpAirBrakeGain : g_jumpAirAccelGain;
            sideGain = g_jumpAirSideGain;
        } else {
            alongGain = wanted.x < len ? g_airBrakeGain : g_airAccelGain;
            sideGain = g_airSideGain;
        }
        f32 along = wanted.x;
        force.z = 0.0f;
        force.y = sideGain * wanted.y;
        force.x = alongGain * (along - len);
        if (self->subState != PLAYER_SUBSTATE_LAUNCHED) {
            f32 gravityScale = self->gravityScale;
            if (self->velocity.z < g_airFallSpeedLimit * Fpu::Sqrt(gravityScale)) {
                force.z = (g_airFallSpeedLimit * Fpu::Sqrt(gravityScale) - self->velocity.z) * g_airFallLimitGain;
            }
        }
        Vu0::Q(worldForce) = Vu0::Rotate(basis, Vu0::Q(force));
        AddColliderForce(self, &worldForce);
        break;
    }
    }
}

// Sets where and when a leap lands: with his feet on landPoint, moving with the target and falling as fast
// as gravity has made him by then.
static inline void StartPlayerLeap(Player* player, f32 flightTime, const Vec4& landPoint, const Vec4& landVel)
{
    player->landingPoseSource->endTime = g_gameTime + flightTime;
    player->landingPoseSource->pos = landPoint;
    player->landingPoseSource->pos.z += PLAYER_FOOT_DEPTH;
    player->landingPoseSource->velocity = landVel;
    player->landingPoseSource->velocity.z = player->velocity.z + flightTime * player->gravity.z;
}

// The square of the distance between two points on the ground plane.
static inline f32 GroundDistanceSquared(const Vec4& from, const Vec4& to)
{
    Vu0::Vec diff = Vu0::Sub(Vu0::Vec::Of(from), Vu0::Vec::Of(to));
    return Vu0::ToFloat(Vu0::DotXY(diff.q, diff.q));
}

// The player's control in the air: the stick's steering, and the leaps he makes by himself.
void ControlPlayerInAir(Player* self, PadRecord* pad)
{
    Vec4 aim;
    // The stick steers, but he keeps his speed: a stick that asks for less of it, down to a quarter of it
    // backward, does not brake him until airMomentumReleased is set.
    switch (self->subState) {
    case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
    case PLAYER_SUBSTATE_LAUNCHED:
    case PLAYER_SUBSTATE_LEAP_TO_TARGET:
    case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
    case PLAYER_SUBSTATE_LEAP_TO_RAIL:
    case PLAYER_SUBSTATE_LEAP_TO_CURVE:
    case PLAYER_SUBSTATE_LEAP_TO_POINT:
    case PLAYER_SUBSTATE_LEAP_TO_HOOK:
    case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
        break;
    default:
        ComputePolarOffset(&aim, self->stickHeading, self->stickLevel * self->airSteerSpeed, 0.0f);
        Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::RotateTransposed(self->headingMatrix, Vu0::Q(aim)), Vu0::Scalar(-1.0f));
        if ((self->subState != PLAYER_SUBSTATE_JUMP || self->jumpStickPhase == JUMP_STICK_NONE)
            && self->airMomentumReleased == 0) {
            Vec4 dir;
            Vec4 side;
            dir = self->velocity;
            dir.z = 0.0f;
            f32 speed = Vu0::ToFloat(NormalizeVectorOr(dir, g_unitXVector));
            f32 along = SplitVectorAlongAxis(&aim, &dir, NULL, &side);
            if (along < speed && speed * -0.25f < along) {
                Vu0::Q(aim) = Vu0::MulAddX(Vu0::Q(side), Vu0::Q(dir), Vu0::Scalar(speed));
            }
        }
        self->steerDirection = aim;
        break;
    }
    // Leap by himself into a barrel or to a leap target point that he is about to pass.
    switch (self->subState) {
    case PLAYER_SUBSTATE_DOUBLE_JUMP:
        if (!(g_doubleJumpLeapDelay[0] < g_gameTime - self->subStateStartTime)) {
            return;
        }
        // fall through
    case PLAYER_SUBSTATE_JUMP_RISE:
    case PLAYER_SUBSTATE_FALL:
    case PLAYER_SUBSTATE_BARREL_EXIT:
    default: {
        Vec4 bestLandPoint;
        Vec4 landVel;
        Vec4 bestLandVel;
        ListFrame frame;
        Barrel* bestBarrel = NULL;
        LeapTargetPoint* bestPoint = NULL;
        f32 bestCost = LEAP_MAX_COST;
        f32 bestTime;
        f32 time;
        f32 cost;
        for (Barrel* barrel = (Barrel*)g_barrelList.head; barrel; barrel = (Barrel*)barrel->listLink.next) {
            if (LEAP_SEARCH_RADIUS * LEAP_SEARCH_RADIUS < GroundDistanceSquared(barrel->worldPos, self->worldPos)) {
                continue;
            }
            if (barrel->worldPos.z + barrel->maxHeightAbove < self->worldPos.z) {
                continue;
            }
            ScorePlayerLanding(self, &self->velocity, barrel, &barrel->worldPos, NULL, &time, &cost, &aim, &landVel);
            if (bestCost < cost) {
                continue;
            }
            // Only one that he will soon pass within 100 of or, while he falls, within 25 of.
            Vec4 relPos;
            Vec4 relVel;
            Vec4 relEnd;
            f32 segmentParam;
            f32 distance;
            Vu0::Q(relPos) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(barrel->pos));
            Vu0::Q(relVel) = Vu0::Sub(Vu0::Q(self->velocity), Vu0::Q(barrel->velocity));
            Vu0::Q(relEnd) = Vu0::MulAddX(Vu0::Q(relPos), Vu0::Q(relVel), Vu0::Scalar(MinF(LEAP_LOOKAHEAD_TIME, time)));
            relPos.z = relEnd.z = 0.0f;
            MeasurePointToSegment(&g_zeroVector, &relPos, &relEnd, &segmentParam, &distance);
            if ((distance > 100.0f || segmentParam == 0.0f) && (distance > 25.0f || self->velocity.z > 0.0f)) {
                continue;
            }
            bestBarrel = barrel;
            bestPoint = NULL;
            bestLandPoint = aim;
            bestLandVel = landVel;
            bestTime = time;
            bestCost = cost;
        }
        for (LeapTargetPoint* point = (LeapTargetPoint*)g_leapTargetPointList.head; point;
             point = (LeapTargetPoint*)point->link.next) {
            Vec4 pos;
            Vec4 vel;
            Vec4 relPos;
            Vec4 relVel;
            Vec4 spin;
            Vec4 relEnd;
            f32 segmentParam;
            f32 distance;
            ConvertPositionToWorld(point, &pos);
            if (LEAP_SEARCH_RADIUS * LEAP_SEARCH_RADIUS < GroundDistanceSquared(pos, self->worldPos)) {
                continue;
            }
            ScorePlayerLanding(self, &self->velocity, point->parent, &pos, NULL, &time, &cost, &aim, &landVel);
            if (bestCost < cost) {
                continue;
            }
            ComputeObjectMotionInFrame(point->parent, NULL, &pos, &vel, NULL, NULL, NULL);
            Vu0::Q(relPos) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(pos));
            Vu0::Q(relVel) = Vu0::Sub(Vu0::Q(self->velocity), Vu0::Q(vel));
            Vu0::Q(relEnd) = Vu0::MulAddX(Vu0::Q(relPos), Vu0::Q(relVel), Vu0::Scalar(MinF(LEAP_LOOKAHEAD_TIME, time)));
            relPos.z = relEnd.z = 0.0f;
            MeasurePointToSegment(&g_zeroVector, &relPos, &relEnd, &segmentParam, &distance);
            if ((distance > point->radius || segmentParam == 0.0f)
                && (point->radius * 0.25f < distance || self->velocity.z > 0.0f)) {
                continue;
            }
            bestPoint = point;
            bestBarrel = NULL;
            bestLandPoint = aim;
            bestLandVel = landVel;
            bestTime = time;
            bestCost = cost;
        }
        if (bestBarrel && (self->state != PLAYER_STATE_AIR || self->subState != PLAYER_SUBSTATE_BARREL_EXIT)) {
            Barrel* previous = self->barrel;
            if (previous != bestBarrel) {
                InitContactPairFlags(self->world, bestBarrel);
                if (previous) {
                    InitContactPairFlags(self->world, previous);
                }
            }
            StartPlayerLeap(self, bestTime, bestLandPoint, bestLandVel);
            self->barrel = bestBarrel;
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_LEAP_INTO_BARREL);
            return;
        }
        if (bestPoint) {
            StartPlayerLeap(self, bestTime, bestLandPoint, bestLandVel);
            self->leapTarget = bestPoint;
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_LEAP_TO_TARGET);
        }
        return;
    }
    case PLAYER_SUBSTATE_JUMP:
    case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
    case PLAYER_SUBSTATE_JUMP_ATTACK:
    case PLAYER_SUBSTATE_DIVE_COLLECTION:
    case PLAYER_SUBSTATE_LEAP_TO_TARGET:
    case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
    case PLAYER_SUBSTATE_LEAP_TO_RAIL:
    case PLAYER_SUBSTATE_LEAP_TO_CURVE:
    case PLAYER_SUBSTATE_LEAP_TO_POINT:
    case PLAYER_SUBSTATE_LEAP_TO_HOOK:
    case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
        return;
    }
}

#define LEDGE_WALL_NORMAL_Z 0.55f       // a face whose normal z is below it is a wall

// Finds the way a ledge's edge faces: for an edge between a floor and a wall, the horizontal normal of the
// edge on the wall's side. Returns 0 for any other edge.
s32 ComputeLedgeEdgeNormal(Collider* self, Collider* collider, MeshEdge* edge, Vec4* outNormal)
{
    CollisionMesh* mesh = &collider->meshCopy;
    MeshFace* faces = mesh->faces;
    MeshFace* faceA = &faces[edge->face[0]];
    MeshFace* faceB = &faces[edge->face[1]];
    MeshFace* wall;
    if (faceA->normal.z > FLOOR_MIN_NORMAL_Z && faceB->normal.z < LEDGE_WALL_NORMAL_Z) {
        wall = faceB;
    } else if (faceA->normal.z < LEDGE_WALL_NORMAL_Z && faceB->normal.z > FLOOR_MIN_NORMAL_Z) {
        wall = faceA;
    } else {
        return 0;
    }
    Vec4* verts = mesh->verts;
    Vec4 edgeDir;
    Vec4 normal;
    u128 endB = Vu0::Q(verts[edge->v[1]]);
    u128 endA = Vu0::Q(verts[edge->v[0]]);
    Vu0::Q(edgeDir) = Vu0::Sub(endB, endA);
    // The edge's horizontal normal (the edge turned a quarter about z), toward the wall's side.
    normal.z = 0.0f;
    normal.y = edgeDir.x;
    normal.x = -edgeDir.y;
    Vu0::Set(normal, Vu0::NormalizeOr(Vu0::Q(normal), Vu0::Q(g_unitXVector)));
    if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(normal), Vu0::Q(wall->normal))) < 0.0f) {
        Vu0::Q(normal) = Vu0::MulX(Vu0::Q(normal), Vu0::Scalar(-1.0f));
    }
    *outNormal = normal;
    return 1;
}

#define LEDGE_PROBE_SEGMENT_COUNT 11
#define LEDGE_PROBE_CLEAR_COUNT 2       // the first segments, which must meet nothing

// Whether there is room to hang from and to stand on a ledge at point: nothing in front of it, the way it is
// facing, or over it, and a floor behind it.
s32 IsLedgeUsable(Collider* self, Vec4* point, Vec4* facing)
{
    Mat3 axes;
    Mat4A frame;
    Vec4 segStart;
    Vec4 segEnd;
    ColliderSpan span;
    axes.r[0] = *facing;
    s32 floorHits = 0;
    BuildPerpendicularPair(&axes.r[0], &axes.r[1], &g_unitZVector, &g_unitZVector);
    BuildMatrixFromRotationAndTranslation(point, &axes, &frame);
    for (s32 end = 0; (u32)end < LEDGE_PROBE_SEGMENT_COUNT * 2; end += 2) {
        TransformByMatrixWithW(&frame, &g_ledgeProbeSegments[end], 1.0f, &segStart);
        TransformByMatrixWithW(&frame, &g_ledgeProbeSegments[end + 1], 1.0f, &segEnd);
        for (ContactRow* row = self->contacts->head; row; row = row->next) {
            Collider* other = row->other;
            if (other->colliderFlags & COLLIDER_FLAG_BODY_UNTOUCHABLE) {
                continue;
            }
            for (Collider* part = (Collider*)other->parts.head; part; part = (Collider*)part->partLink.next) {
                if (part->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
                    continue;
                }
                if (CollectColliderSpans(part, &segStart, &segEnd, 1, &span) > 0) {
                    if (end < LEDGE_PROBE_CLEAR_COUNT * 2 || span.time[0] == 0.0f) {
                        return 0;
                    }
                    if (span.normal[0].z > FLOOR_MIN_NORMAL_Z) {
                        floorHits++;
                    }
                }
            }
        }
    }
    return floorHits >= 2;
}

#define LEDGE_VERTEX_EDGE_MAX 64    // the most edges gathered around a contact's vertex

// The scratch space of ComputeLedgeFacing.
union LedgeScratch {
    MeshEdge* vertexEdges[LEDGE_VERTEX_EDGE_MAX];
    struct {
        Vec4 edgeFacing;
        ColliderSpan span;
    };
};
typedef char check_LedgeScratch[sizeof(LedgeScratch) == 0x100 ? 1 : -1];

// Adds the way an edge faces to sum, when it is a ledge that touches Sly's shape.
static inline void AddLedgeEdgeFacing(Collider* self, Collider* part, MeshEdge* edge, LedgeScratch& scratch,
                                      u128& sum, s32& found)
{
    if (ComputeLedgeEdgeNormal(self, part, edge, &scratch.edgeFacing) != 0) {
        Vec4* verts = part->meshCopy.verts;
        if (CollectFaceTreeSpans(self->tree.nodes, verts + edge->v[0], verts + edge->v[1], NULL, 2, &scratch.span) > 0) {
            found = 1;
            sum = Vu0::Add(sum, Vu0::Q(scratch.edgeFacing));
        }
    }
}

// Finds the way the ledge at a contact with part faces, from the edges round the feature touched (feature,
// by the ContactKind), and returns whether the ledge can be grabbed.
s32 ComputeLedgeFacing(Collider* self, Collider* part, Vec4* point, s32 kind, MeshFeature feature, Vec4* outFacing)
{
    LedgeScratch scratch __attribute__((aligned(16)));
    Vec4 edgeFacing;
    switch (kind) {
    case CONTACT_KIND_VERTEX_FACE: {
        CollisionMesh* mesh = &part->meshCopy;
        u128 sum = Vu0::Q(g_zeroVector);
        s32 found = 0;
        s32 vertex = feature.vertex - mesh->verts;
        s32 edgeCount = CollectVertexEdges(mesh, &part->tree, vertex, LEDGE_VERTEX_EDGE_MAX, scratch.vertexEdges);
        for (s32 i = 0; i < edgeCount; i++) {
            if (ComputeLedgeEdgeNormal(self, part, scratch.vertexEdges[i], &edgeFacing) != 0) {
                found = 1;
                sum = Vu0::Add(sum, Vu0::Q(edgeFacing));
            }
        }
        if (found == 0) {
            return 0;
        }
        Vu0::Q(*outFacing) = Vu0::NormalizeOr(sum, Vu0::Q(g_unitXVector));
        break;
    }
    case CONTACT_KIND_EDGE_EDGE:
        if (ComputeLedgeEdgeNormal(self, part, feature.edge, outFacing) == 0) {
            return 0;
        }
        break;
    case CONTACT_KIND_EDGE_FACE: {
        MeshFace* face = feature.face;
        if (face->normal.z < FLOOR_MIN_NORMAL_Z) {
            return 0;
        }
        u128 sum = Vu0::Q(g_zeroVector);
        s32 found = 0;
        // The face's own edges, and those it lies across.
        for (MeshEdge* edge = face->edges; edge; edge = edge->next) {
            AddLedgeEdgeFacing(self, part, edge, scratch, sum, found);
        }
        for (MeshEdge* edge = face->acrossEdges; edge; edge = edge->link) {
            AddLedgeEdgeFacing(self, part, edge, scratch, sum, found);
        }
        if (found == 0) {
            return 0;
        }
        Vu0::Q(*outFacing) = Vu0::NormalizeOr(sum, Vu0::Q(g_unitXVector));
        break;
    }
    default:
        break;
    }
    return IsLedgeUsable(self, point, outFacing);
}

#define LEDGE_GRAB_DELAY 0.15f       // no grab this soon after entering the state

// Returns the highest contact whose ledge the player can grab, with the side of it he is on and the way the
// ledge faces, or null when there is none and for a moment after he leaves the ground.
BodyContact* FindPlayerLedgeContact(Player* self, s32* outSide, Vec4* outFacing)
{
    Vec4 facing;
    Vec4 clearPoint;
    BodyContact* contact;
    if (g_gameTime - self->stateStartTime < LEDGE_GRAB_DELAY) {
        return NULL;
    }
    BodyContact* best = NULL;
    for (ContactRow* row = self->contacts->head; row; row = row->next) {
        for (contact = row->head; contact; contact = contact->next) {
            s32 side = self != contact->end[0].body;
            Collider* other = contact->end[1 - side].part;
            Collider* owner = other;
            // The nearest object with a say in it may refuse hanging.
            while (owner && (owner->colliderFlags & COLLIDER_FLAG_LEDGE_CLASS_MASK) == 0) {
                owner = (Collider*)owner->parent;
            }
            if (owner && (owner->colliderFlags & COLLIDER_FLAG_LEDGE_CLASS_MASK) == COLLIDER_FLAG_LEDGE_CLASS_NO_HANG) {
                continue;
            }
            MeshFeature feature;
            switch (contact->kind) {
            case CONTACT_KIND_VERTEX_FACE:
                if (side == 0) {
                    continue;
                }
                feature = contact->featureEnd0;
                break;
            case CONTACT_KIND_EDGE_EDGE:
                if (side == 0) {
                    feature = contact->featureEnd1;
                } else {
                    feature = contact->featureEnd0;
                }
                break;
            case CONTACT_KIND_EDGE_FACE:
                if (side == 1) {
                    continue;
                }
                feature = contact->featureEnd1;
                break;
            default:
                continue;
            }
            if (ComputeLedgeFacing(self, other, &contact->end[1 - side].point, contact->kind, feature, &facing) == 0) {
                continue;
            }
            if ((self->stateBits & CONTACT_STATE_MOTION_CURRENT) == 0
                || (contact->end[1 - side].body->stateBits & CONTACT_STATE_MOTION_CURRENT) == 0) {
                ComputeContactVelocities(self->world, 1, &contact);
            }
            // Not while moving up away from it, nor where the space above and behind is solid.
            if (g_contactSideSigns[side] * contact->relativeVelocity.z > 0.0f) {
                continue;
            }
            Vu0::Q(clearPoint) = Vu0::MulAddX2(Vu0::Vec::Of(contact->end[1 - side].point),
                                               Vu0::Vec::Of(facing), Vu0::Vec::Scalar(-g_ledgeClearanceBack),
                                               Vu0::Vec::Of(g_unitZVector),
                                               Vu0::Vec::LoadScalar(g_ledgeClearanceHeight)).q;
            if (FindFaceTreeNodeForPoint(&clearPoint, other->tree.nodes) != 0) {
                continue;
            }
            // Bug: reads the best contact's point by this contact's side, which can be Sly's own end of that one.
            if (!best || !(contact->end[1 - side].point.z < best->end[1 - side].point.z)) {
                *outSide = side;
                *outFacing = facing;
                best = contact;
            }
        }
    }
    return best;
}

// The state the player takes up on the ground, by the stick and the gaits he has.
s32 ChoosePlayerGroundState(Player* self)
{
    s32 next;
    if (self->stickLevel > 0.0f) {
        if (self->runBlend) {
            next = PLAYER_STATE_RUN;
        } else {
            next = self->strafeBlend ? PLAYER_STATE_STRAFE : PLAYER_STATE_STAND;
        }
    } else {
        next = PLAYER_STATE_STAND;
    }
    return next;
}

// Begins a walk of a list, as BeginListWalk does (list_walk.h).
static inline void BeginListWalkFromFrame(ListFrame* it, ObjectList* list)
{
    it->list = list;
    it->link = (u8*)list;
    it->offset = it->list->offset;
    it->prev = g_activeListFrames;
    g_activeListFrames = it;
}

#define DIVE_HIT_MAX 32  // mesh hits read per collider

// Dive Collection's landing: hits everything near the ground under the player, and pushes it away from him.
void SendDiveLandingEvents(Player* self)
{
    ValueRange band;
    ListFrame frame;
    s32 count;
    Collider** list;
    s32 i;

    if (!IsObjectAttached(self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION])) {
        return;
    }
    StartCameraShake(g_camera);
    PushBackMemoryMark();
    GatherCollidersInSphere(self->world, self, g_diveLandingRadius, &self->worldPos, NULL, NULL, &count, &list);
    for (i = 0; i < count; i++) {
        list[i]->colliderFlags |= COLLIDER_FLAG_DIVE_GATHERED;
    }
    band.lo = self->groundContactPoint.z + g_diveLandingHeightBand.lo;
    band.hi = self->groundContactPoint.z + g_diveLandingHeightBand.hi;
    BeginListWalkFromFrame(&frame, &g_aimSpotList.list);
    for (AimSpot* spot = NextInList<AimSpot>(&frame); spot; spot = NextInList<AimSpot>(&frame)) {
        ObjectEvent ev;
        Vec4 pos;
        f32 range = g_diveLandingRadius;
        s32 far;
        // A spot of a gathered collider is left to it. Coins are reached from farther off.
        PlacedObject* ancestor = spot->parent;
        if (ancestor) {
            u64 isGathered;
            do {
                if (ancestor->desc->flags & CLASS_FLAG_COLLIDER) {
                    isGathered = ((Collider*)ancestor)->colliderFlags & COLLIDER_FLAG_DIVE_GATHERED;
                    if (isGathered) {
                        break;
                    }
                }
                if (IsObjectOfKind(ancestor, CLASS_COIN_PICKUP)) {
                    range = g_diveLandingCoinRadius;
                }
                isGathered = 0;
                ancestor = ancestor->parent;
            } while (ancestor);
            if (isGathered) {
                continue;
            }
        }
        GetObjectWorldPosition(spot, &pos);
        far =
            range < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->groundContactPoint)),
                                                      Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->groundContactPoint)))))
            - spot->radius;
        if (far) {
            continue;
        }
        if (pos.z + spot->radius < band.lo || band.hi < pos.z - spot->radius) {
            continue;
        }
        ev.Clear();
        ev.source = self;
        ev.target = spot;
        {
            Vu0::Vec away = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(self->groundContactPoint));
            ev.pos = pos;
            Vu0::Set(ev.velocity, Vu0::MulX(NormalizeOrElse(away, Vu0::Vec::Of(g_unitXVector)),
                                            Vu0::Vec::LoadScalar(g_diveLandingPushSpeed)).q);
            ev.strength = self->mass * g_diveLandingStrengthPerMass;
            ev.attackMask = ATTACK_KIND_DIVE_LANDING;
        }
        DeliverObjectEvent(&ev, 0, NULL);
    }
    for (i = 0; i < count; i++) {
        Collider* collider = list[i];
        ObjectEvent ev;
        if (!IsObjectAttached(collider)) {
            continue;
        }
        if (collider->colliderFlags & COLLIDER_FLAG_SPHERE) {
            s32 outside =
                g_diveLandingRadius < Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(collider->worldPos),
                                                                        Vu0::Q(self->groundContactPoint))))
                || collider->worldPos.z + collider->sphereRadius < band.lo
                    || band.hi < collider->worldPos.z - collider->sphereRadius;
            if (outside) {
                continue;
            }
        } else if (collider->tree.nodes) {
            MeshHitEntry hits[DIVE_HIT_MAX];
            s32 hitCount = CollectSphereMeshHits(&self->groundContactPoint, g_diveLandingRadius,
                                                 collider->tree.cutNodeCapacity, collider->tree.nodes, NULL,
                                                 &collider->meshCopy, DIVE_HIT_MAX, hits);
            s32 j;
            for (j = 0; j < hitCount; j++) {
                if (IsInsideRange(&band, hits[j].point.z)) {
                    break;
                }
            }
            if (j >= hitCount) {
                continue;
            }
        }
        ev.Clear();
        ev.source = self;
        ev.target = collider;
        if (collider->meshCopy.vertCount > 0) {
            ev.pos = collider->meshCopy.verts[RandomIntInRange(0, collider->meshCopy.vertCount - 1)];
        } else {
            ev.pos = collider->worldPos;
        }
        Vu0::Vec away = Vu0::Sub(Vu0::Vec::Of(collider->worldPos), Vu0::Vec::Of(self->groundContactPoint));
        Vu0::Set(ev.velocity, Vu0::MulX(NormalizeOrElse(away, Vu0::Vec::Of(g_unitXVector)),
                                        Vu0::Vec::LoadScalar(g_diveLandingPushSpeed)).q);
        ev.strength = self->mass;
        ev.strength *= g_diveLandingStrengthPerMass;
        ev.attackMask = ATTACK_KIND_DIVE_LANDING;
        DeliverObjectEvent(&ev, 0, NULL);
    }
    for (i = 0; i < count; i++) {
        list[i]->colliderFlags &= ~COLLIDER_FLAG_DIVE_GATHERED;
    }
    PopBackMemoryMark();
    EndListWalk(&frame);
}

#define STUCK_CHECK_INTERVAL 1.0f  // seconds in the sub-state before, and between, the checks
#define STUCK_MIN_PUSH_Z -0.1f     // above it, the z of down plus the pushes means the contacts hold Sly up

// The contact's normal, pointing toward the player.
static inline Vu0::Vec ContactNormalFrom(Player* body, BodyContact* contact)
{
    Vu0::Vec normal = Vu0::Vec::Of(contact->normal);
    if (contact->end[0].body != body) {
        normal = Vu0::MulX(normal, Vu0::Vec::Scalar(-1.0f));
    }
    return normal;
}

// Whether the player is wedged in the air: not on any ground for a second, yet held up by what he touches.
// Looked at once a second.
s32 IsPlayerStuckInAir(Player* self)
{
    Vec4 push;
    ContactRow* row;
    BodyContact* contact;
    s32 contactCount = 0;
    f32 now = g_gameTime;
    if (now - self->subStateStartTime < STUCK_CHECK_INTERVAL) {
        return 0;
    }
    if (now - self->stuckCheckTime < STUCK_CHECK_INTERVAL) {
        return 0;
    }
    self->stuckCheckTime = now;
    if (self->groundContact != 0) {
        return 0;
    }
    BodyContactTable* contactTable = self->contacts;
    if (contactTable) {
        for (row = contactTable->head; row; row = row->next) {
            for (contact = row->head; contact; contact = contact->next) {
                contactCount++;
            }
        }
    }
    if (contactCount == 0) {
        return 0;
    }
    // The least push of each contact, together, that holds him up against down.
    PushBackMemoryMark();
    Vu0::Vec down = Vu0::MulX(Vu0::Vec::Of(g_unitZVector), Vu0::Vec::Scalar(-1.0f));
    f32* gram = (f32*)AllocateBackMemory(contactCount * contactCount * sizeof(f32));
    f32* downDots = (f32*)AllocateBackMemory(contactCount * sizeof(f32));
    f32* weights = (f32*)AllocateBackMemory(contactCount * sizeof(f32));
    f32* cursor = gram;
    for (row = self->contacts->head; row; row = row->next) {
        for (contact = row->head; contact; contact = contact->next) {
            Vu0::Vec normal = ContactNormalFrom(self, contact);
            for (ContactRow* otherRow = self->contacts->head; otherRow; otherRow = otherRow->next) {
                for (BodyContact* other = otherRow->head; other; other = other->next) {
                    Vu0::Vec otherNormal = ContactNormalFrom(self, other);
                    Vu0::StoreX(*cursor, Vu0::Dot(normal, otherNormal).q);
                    cursor++;
                }
            }
        }
    }
    cursor = downDots;
    for (row = self->contacts->head; row; row = row->next) {
        for (contact = row->head; contact; contact = contact->next) {
            Vu0::Vec normal = ContactNormalFrom(self, contact);
            Vu0::StoreX(*cursor, Vu0::Dot(normal, down).q);
            cursor++;
        }
    }
    SolveActiveSetSystem(contactCount, gram, downDots, weights);
    Vu0::Q(push) = down.q;
    cursor = weights;
    for (row = self->contacts->head; row; row = row->next) {
        for (contact = row->head; contact; contact = contact->next) {
            Vu0::Vec normal = ContactNormalFrom(self, contact);
            Vu0::Q(push) = Vu0::MulAddX(Vu0::Vec::Of(push), normal, Vu0::Vec::Scalar(*cursor++)).q;
        }
    }
    PopBackMemoryMark();
    return STUCK_MIN_PUSH_Z < push.z;
}

#define AIR_LAND_DELAY 0.15f     // a landing this soon after entering the state does not count

// Moves the end of the leap in flight to where its target will be, moving at targetVel.
static inline void RetargetPlayerLeap(Player* player, const Vec4& targetPos, const Vec4& targetVel)
{
    player->landingPoseSource->pos = targetPos;
    player->landingPoseSource->pos.z += PLAYER_FOOT_DEPTH;
    player->landingPoseSource->velocity = targetVel;
    player->landingPoseSource->velocity.z =
        player->velocity.z + (player->landingPoseSource->endTime - g_gameClock.time) * player->gravity.z;
}

// Updates the player in the air: his facing, a ledge to grab, and how each sub-state ends.
void UpdatePlayerInAir(Player* self)
{
    Vec4 ledgeFacing;
    Vec4 targetPos;
    Vec4 targetVel;
    s32 side;
    if (self->caneMode == PLAYER_CANE_MODE_NONE) {
        switch (self->subState) {
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
            ComputePlaceOnSneakPoint(self->sneakPoint, NULL, &self->heading, self->sneakPointPlace);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
            ComputePlaceOnSneakCurve(self->sneakCurve, NULL, &self->heading, self->sneakCurvePos);
            break;
        default:
            if (g_airFaceVelocitySpeed < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(self->velocity), Vu0::Q(self->velocity))))) {
                self->heading = ArctangentOfRatio(self->velocity.y, self->velocity.x);
            }
            break;
        case PLAYER_SUBSTATE_JUMP:
            self->heading = self->stickHeading;
            break;
        case PLAYER_SUBSTATE_JUMP_ATTACK:
        case PLAYER_SUBSTATE_DIVE_COLLECTION:
            break;
        }
    } else if (!AimPlayerAtTarget(self)) {
        self->heading = self->stickHeading;
    }
    // A stick that is not pushed at once, or only tapped, lets go of the momentum.
    switch (self->jumpStickPhase) {
    case JUMP_STICK_WAITING:
        if (self->stickLevel == 1.0f) {
            self->jumpStickPhase = JUMP_STICK_HELD_FULL;
            self->stickFullTime = g_gameTime;
        } else if (g_jumpStickFullWindow < g_gameTime - self->jumpStartTime) {
            self->airMomentumReleased = 1;
        }
        break;
    case JUMP_STICK_HELD_FULL:
        if (self->stickLevel < 1.0f) {
            self->jumpStickPhase = JUMP_STICK_RELEASED;
            self->stickReleaseTime = g_gameClock.time;
            if (g_gameClock.time - self->stickFullTime < g_jumpStickTapDuration) {
                self->airMomentumReleased = 1;
            }
        }
        break;
    case JUMP_STICK_NONE:
        if (self->stickLevel > 0.0f) {
            self->airMomentumReleased = 1;
        }
        break;
    }
    BodyContact* hit = FindPlayerLedgeContact(self, &side, &ledgeFacing);
    if (hit) {
        ContactEnd* hitEnd = &hit->end[1 - side];
        Collider* part = hitEnd->part;
        self->ledgeCollider = part;
        TransformPointBetweenFrames(NULL, part, &hitEnd->point, &self->ledgeLocalPoint);
        self->ledgeKind = hit->kind;
        MeshFeature feature;
        if (side == 0) {
            feature = hit->featureEnd1;
        } else {
            feature = hit->featureEnd0;
        }
        self->ledgeFeature = feature;
        self->ledgeFacing = ledgeFacing;
        SetPlayerState(self, PLAYER_STATE_LEDGE_HANG, PLAYER_SUBSTATE_NONE);
        return;
    }
    if (IsPlayerStuckInAir(self)) {
        TossPlayerAtTarget(self, NULL, 0.0f);
        return;
    }
    // Land, or keep the leap aimed at a target that moves.
    switch (self->subState) {
    // Holding Cross through the start of the jump keeps the momentum.
    case PLAYER_SUBSTATE_JUMP:
        if (self->velocity.z < 0.0f) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        } else if (g_jumpSubStateDuration < g_gameTime - self->subStateStartTime) {
            if (!(g_padRecord.buttons & PAD_BUTTON_CROSS) && self->jumpStickPhase != JUMP_STICK_NONE) {
                self->airMomentumReleased = 1;
            }
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_JUMP_RISE);
        }
        break;
    case PLAYER_SUBSTATE_JUMP_RISE:
    case PLAYER_SUBSTATE_BARREL_EXIT:
        if (self->groundContact != 0 && g_gameTime - self->stateStartTime > AIR_LAND_DELAY) {
            SetPlayerState(self, ChoosePlayerGroundState(self), PLAYER_SUBSTATE_NONE);
        } else if (self->velocity.z < 0.0f) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        }
        break;
    case PLAYER_SUBSTATE_LAUNCHED:
        if (self->groundContact != 0) {
            f32 minAirTime = AIR_LAND_DELAY;
            if (minAirTime < g_gameTime - self->stateStartTime) {
                SetPlayerState(self, ChoosePlayerGroundState(self), PLAYER_SUBSTATE_NONE);
            }
        }
        break;
    case PLAYER_SUBSTATE_FALL:
        if (self->groundContact != 0) {
            SetPlayerState(self, ChoosePlayerGroundState(self), PLAYER_SUBSTATE_NONE);
        }
        break;
    case PLAYER_SUBSTATE_LEAP_INTO_BARREL: {
        const GameClock& clock = g_gameClock;
        StoredPoseSource* landing = self->landingPoseSource;
        if (landing->endTime < clock.time) {
            self->contextMode = PLAYER_CONTEXT_MODE_BARREL;
            SetPlayerState(self, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        ComputeObjectFrameAhead(self->barrel, NULL, landing->endTime - g_gameClock.time, &targetPos, NULL, &targetVel, NULL);
        RetargetPlayerLeap(self, targetPos, targetVel);
        break;
    }
    case PLAYER_SUBSTATE_JUMP_ATTACK:
        if (self->groundContact != 0 && g_jumpAttackLandDelay < g_gameTime - self->subStateStartTime) {
            SetPlayerState(self, ChoosePlayerGroundState(self), PLAYER_SUBSTATE_NONE);
        }
        break;
    case PLAYER_SUBSTATE_DIVE_COLLECTION:
        if (self->groundContact != 0 && g_diveLandingDelay < g_gameTime - self->subStateStartTime) {
            f32 markerTime = GetAnimationMarkerTime(self->diveCollectionAnim, DIVE_MARKER_LIFT);
            if (self->stateAnimPlayer->time < markerTime) {
                SendDiveLandingEvents(self);
                SeekAnimationPlayer(self->stateAnimPlayer, ANIM_SEEK_ABSOLUTE, markerTime, self->stateAnimPlayer->speed);
            }
        }
        break;
    case PLAYER_SUBSTATE_LEAP_TO_TARGET: {
        const GameClock& clock = g_gameClock;
        StoredPoseSource* landing = self->landingPoseSource;
        if (landing->endTime < clock.time) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            break;
        }
        targetPos = self->leapTarget->pos;
        targetVel = g_zeroVector;
        TransformStateAhead(self->leapTarget->parent, NULL, landing->endTime - g_gameClock.time, &targetPos,
                             NULL, &targetVel, NULL);
        RetargetPlayerLeap(self, targetPos, targetVel);
        break;
    }
    case PLAYER_SUBSTATE_LEAP_TO_SPIRE: {
        const GameClock& clock = g_gameClock;
        StoredPoseSource* landing = self->landingPoseSource;
        if (landing->endTime < clock.time) {
            self->contextMode = PLAYER_CONTEXT_MODE_SPIRE;
            SetPlayerState(self, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        targetPos = self->spire->pos;
        targetVel = g_zeroVector;
        TransformStateAhead(self->spire->parent, NULL, landing->endTime - g_gameClock.time, &targetPos, NULL, &targetVel, NULL);
        RetargetPlayerLeap(self, targetPos, targetVel);
        break;
    }
    case PLAYER_SUBSTATE_LEAP_TO_RAIL: {
        const GameClock& clock = g_gameClock;
        StoredPoseSource* landing = self->landingPoseSource;
        if (landing->endTime < clock.time) {
            self->contextMode = PLAYER_CONTEXT_MODE_RAIL;
            SetPlayerState(self, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        PathCurve* curve = self->rail->curve;
        if (curve->vt->sampleAtTime) {
            curve->vt->sampleAtTime(curve, self->railTime, &targetPos, NULL);
        }
        TransformStateAhead(self->rail->parent, NULL, self->landingPoseSource->endTime - g_gameClock.time,
                             &targetPos, NULL, NULL, NULL);
        self->landingPoseSource->pos = targetPos;
        self->landingPoseSource->pos.z += PLAYER_FOOT_DEPTH;
        break;
    }
    case PLAYER_SUBSTATE_LEAP_TO_POINT: {
        const GameClock& clock = g_gameClock;
        StoredPoseSource* landing = self->landingPoseSource;
        if (landing->endTime < clock.time) {
            self->contextMode = self->sneakPoint->sneakMode;
            SetPlayerState(self, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        ComputePlaceOnSneakPoint(self->sneakPoint, &targetPos, NULL, self->sneakPointPlace);
        TransformPointBetweenFrames(NULL, self->sneakPoint->parent, &targetPos, &targetPos);
        targetVel = g_zeroVector;
        TransformStateAhead(self->sneakPoint->parent, NULL,
                             self->landingPoseSource->endTime - g_gameClock.time, &targetPos, NULL, &targetVel,
                             NULL);
        RetargetPlayerLeap(self, targetPos, targetVel);
        break;
    }
    case PLAYER_SUBSTATE_LEAP_TO_CURVE: {
        const GameClock& clock = g_gameClock;
        StoredPoseSource* landing = self->landingPoseSource;
        if (landing->endTime < clock.time) {
            self->contextMode = self->sneakCurve->sneakMode;
            SetPlayerState(self, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        ComputePlaceOnSneakCurve(self->sneakCurve, &targetPos, NULL, self->sneakCurvePos);
        TransformPointBetweenFrames(NULL, self->sneakCurve->parent, &targetPos, &targetPos);
        targetVel = g_zeroVector;
        TransformStateAhead(self->sneakCurve->parent, NULL,
                             self->landingPoseSource->endTime - g_gameClock.time, &targetPos, NULL, &targetVel,
                             NULL);
        RetargetPlayerLeap(self, targetPos, targetVel);
        break;
    }
    case PLAYER_SUBSTATE_LEAP_TO_HOOK: {
        StoredPoseSource* landing = self->landingPoseSource;
        if (landing->endTime < g_gameTime) {
            SetPlayerState(self, PLAYER_STATE_SWING, PLAYER_SUBSTATE_SWING);
        } else {
            ScorePlayerGrabLeap(self, self->swingHook->parent, landing->endTime - g_gameTime,
                                &self->swingHook->pos, NULL, &landing->pos, &landing->velocity);
        }
        break;
    }
    case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
        if (self->landingPoseSource->endTime < g_gameTime) {
            SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_GRAB);
        }
        break;
    case PLAYER_SUBSTATE_DOUBLE_JUMP:
        if (self->groundContact != 0) {
            SetPlayerState(self, ChoosePlayerGroundState(self), PLAYER_SUBSTATE_NONE);
        }
        break;
    }
    // A leap whose arc now needs too great a change of velocity is abandoned for a fall.
    if (self->subState <= PLAYER_SUBSTATE_LEAP_TO_CLIMB) {
        if (self->subState >= PLAYER_SUBSTATE_LEAP_TO_TARGET) {
            f32 remaining = self->landingPoseSource->endTime - g_gameClock.time + g_gameClock.dt;
            EvaluateHermiteVectorSegment(remaining, 0.0f, 1.0f, &self->pos, &self->velocity,
                                         &self->landingPoseSource->pos, &self->landingPoseSource->velocity,
                                         NULL, NULL, &targetPos);
            EvaluateHermiteVectorSegment(remaining, remaining, 1.0f, &self->pos, &self->velocity,
                                         &self->landingPoseSource->pos, &self->landingPoseSource->velocity,
                                         NULL, NULL, &targetVel);
            if (g_leapMaxVelocityChange < (Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(targetPos)))
                                           + Vu0::ToFloat(Vu0::Length(Vu0::Q(targetVel))))
                * (remaining * 0.5f)) {
                SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            }
        }
    }
}

// Finds when a fall from start under the player's gravity comes down to the height of target, which moves at
// targetVel. Returns 0 when it never does.
s32 SolveArrivalTimeAtHeight(Player* self, Vec4* start, Vec4* velocity, Vec4* target, Vec4* targetVel, f32* time)
{
    f32 roots[2];
    // z(t) = start.z + (velocity.z - targetVel.z) t + gravity.z t^2 / 2 = target.z
    s32 count = SolveQuadratic(self->gravity.z * 0.5f, velocity->z - targetVel->z, start->z - target->z, roots);
    switch (count) {
    case 0:
        return 0;
    case 1:
        break;
    case 2:
        roots[0] = MaxF(roots[1], roots[0]);
        break;
    }
    if (roots[0] <= 0.0f) {
        return 0;
    }
    *time = roots[0];
    return 1;
}

// The velocity of a jump, by where it starts (Player::jumpKind).
void ComputePlayerJumpVelocity(Player* self, Vec4* velocity)
{
    f32 speedZ;
    switch (self->jumpKind) {
    case PLAYER_JUMP_KIND_FROM_HOLD:
        speedZ = g_holdJumpRiseSpeed * Fpu::Sqrt(self->gravityScale);
        break;
    case PLAYER_JUMP_KIND_FROM_LEDGE:
        speedZ = g_ledgeJumpRiseSpeed * Fpu::Sqrt(self->gravityScale);
        break;
    case PLAYER_JUMP_KIND_HIGH:
        speedZ = g_highJumpRiseSpeed * Fpu::Sqrt(self->gravityScale);
        break;
    case PLAYER_JUMP_KIND_STANDING:
    case PLAYER_JUMP_KIND_RUNNING: {
        // The speed that rises to the apex; gravity.z and belowApex are both negative.
        f32 belowApex = self->worldPos.z - (self->groundContactPoint.z + g_jumpApexHeight);
        speedZ = Fpu::Sqrt(MaxF(0.0f, (2.0f * belowApex) * self->gravity.z));
        break;
    }
    }
    *velocity = self->velocity;
    velocity->z = speedZ;
    // The same off a hook as from anywhere else.
    if (self->state == PLAYER_STATE_SWING) {
        velocity->z = speedZ;
    } else {
        velocity->z = speedZ;
    }
    velocity->z = MaxF(velocity->z, self->velocity.z);
}

// The velocity of a leap up to a spire or a rail: a fixed speed upward, less half the speed of a fall, and
// never slower than he already rises.
void ComputeLeapLaunchVelocity(PlacedObject* self, Vec4* velocity)
{
    *velocity = self->velocity;
    f32 boosted = EvaluateClampedQuadratic(g_leapLaunchRiseCurve, g_leapLaunchRiseRange, velocity->z);
    velocity->z = boosted;
    velocity->z = MaxF(boosted, self->velocity.z);
}

// The velocity of a double jump: a fixed speed upward, less the speed of a fall, and never slower than he
// already rises.
void ComputeDoubleJumpVelocity(PlacedObject* self, Vec4* velocity)
{
    *velocity = self->velocity;
    f32 boosted = EvaluateClampedQuadratic(g_doubleJumpRiseCurve, g_doubleJumpRiseRange, velocity->z);
    velocity->z = boosted;
    velocity->z = MaxF(boosted, self->velocity.z);
}

void InitLeapTargetPointList(void)
{
    SetListLinkOffset(&g_leapTargetPointList, offsetof(LeapTargetPoint, link));
}

void ClearLeapTargetPointList(void)
{
    ClearList(&g_leapTargetPointList);
}

void RegisterLeapTargetPoint(LeapTargetPoint* self)
{
    RegisterObject(self);
    AppendToList(&g_leapTargetPointList, self);
}

void UnregisterLeapTargetPoint(LeapTargetPoint* self)
{
    UnregisterObject(self);
    RemoveFromList(&g_leapTargetPointList, self);
}
