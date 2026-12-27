// SPDX-License-Identifier: CC0-1.0
// The player in the air (PLAYER_STATE_AIR): jumps, falls, leaps and the air attacks, with the ledges he can
// grab.
#include "common.h"
#include "class_id.h"
#include "game_clock.h"
#include "attack_kind.h"
#include "leap_landing.h"
#include "player_state.h"
#include "pad_record.h"
#include "point_object.h"
#include "collider.h"
#include "shapes.h"
#include "player.h"
#include "mesh_hit_entry.h"
#include "placed_object.h"
#include "fpu.h"
#include "vu0.h"
#include "object_event.h"
#include "list_iter.h"
#include "list_walk.h"
#include "aim_spot.h"
#include "functions/active_set_solver.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/collision_mesh.h"
#include "functions/matrix.h"
#include "functions/transform_object.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/object_class.h"
#include "functions/player.h"
#include "functions/player_leap.h"
#include "functions/player_target.h"
#include "functions/point_object.h"
#include "functions/sneak_targets.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/world_contacts.h"
#include "functions/face_tree.h"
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
#include "functions/leap_target_point.h"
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
f32 g_doubleJumpLeapDelay[] = { 0.4f, 0.0f, 0.0f }; // only the first is used
// The segments IsLedgeUsable probes with, two ends each, x pointing away from the ledge: down in front of
// it, over it, and down through an arc of 120 degrees of places to stand behind it.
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
QuadraticCurve g_leapLaunchRiseCurve = { { 682.0f, 0.5f, 0.0f } };
f32 g_leapLaunchRiseRange[] = { -F32_MAX, 682.0f, 0.0f, 0.0f }; // only the first two are used
QuadraticCurve g_doubleJumpRiseCurve = { { 682.0f, 1.0f, 0.0f } };
ValueRange g_doubleJumpRiseRange = { -F32_MAX, 682.0f };

#define AIR_MIN_STICK_LEVEL 0.0001f  // a stick level above it steers
// The leaps ControlPlayerInAir makes by itself.
#define LEAP_SEARCH_RADIUS 600.0f    // on the ground plane
#define LEAP_MAX_COST 1500.0f        // the worst ScorePlayerLanding score taken
#define LEAP_LOOKAHEAD_TIME 0.25f    // how far ahead Sly's own motion is followed
#define LEAP_BARREL_RADIUS 100.0f    // how near he must soon pass to a barrel
// The share of a target's radius within which a fall that gets no nearer still counts.
#define LEAP_FALLING_RADIUS_SCALE 0.25f

// Has the step's force brake a fall that is faster than his top speed. After a launch he falls freely.
static inline void LimitFallSpeed(Player* self, Vec4* force)
{
    if (self->subState == PLAYER_SUBSTATE_LAUNCHED) {
        return;
    }
    f32 gravityScale = self->gravityScale;
    if (self->velocity.z < g_airFallSpeedLimit * Fpu::Sqrt(gravityScale)) {
        force->z = (g_airFallSpeedLimit * Fpu::Sqrt(gravityScale) - self->velocity.z) * g_airFallLimitGain;
    }
}

// Steers the player in the air each frame, by sub-state.
void StepPlayerInAir(Player* self)
{
    TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnRamp);
    switch (self->subState) {
    case PLAYER_SUBSTATE_LAUNCHED:
        if (self->stickLevel > AIR_MIN_STICK_LEVEL) {
            Vec4 stickVelocity;
            Vec4 wanted;
            ComputePolarOffset(&stickVelocity, self->stickHeading, self->stickLevel * self->airSteerSpeed, 0.0f);
            Vu0::Q(wanted) = Vu0::Add(Vu0::Q(self->airSteerVelocity), Vu0::Q(stickVelocity));
            wanted.z = self->velocity.z;
            SteerColliderTowardPosition(self, NULL, NULL, &wanted, g_launchedVelocityGain, g_gameClock.dt);
        }
        break;
    // Dive Collection: he floats against gravity until the lift marker, and holds still until the rest
    // marker.
    case PLAYER_SUBSTATE_DIVE_COLLECTION: {
        Vec4 lift;
        Vec4 wanted;
        f32 restUntil = GetAnimationMarkerTime(self->diveCollectionAnim, DIVE_MARKER_REST);
        f32 liftUntil = GetAnimationMarkerTime(self->diveCollectionAnim, DIVE_MARKER_LIFT);
        if (self->stateAnimPlayer->time < liftUntil) {
            Vu0::Q(lift) = Vu0::Negate(Vu0::Q(self->gravity));
            AddColliderForce(self, &lift);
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
        Vec4 dir = self->velocity;
        Vec4 wanted;
        Vec4 force;
        Mat3 basis;
        Vec4 worldForce;
        dir.z = 0.0f;
        f32 len = NormalizeVector(dir, g_unitXVector);
        BuildBasisFromX(&dir, &basis);
        Vu0::Q(wanted) = Vu0::RotateTransposed(basis, Vu0::Q(self->airSteerVelocity));
        f32 alongGain;
        f32 sideGain;
        if (self->subState == PLAYER_SUBSTATE_JUMP) {
            alongGain = wanted.x < len ? g_jumpAirBrakeGain : g_jumpAirAccelGain;
            sideGain = g_jumpAirSideGain;
        } else {
            alongGain = wanted.x < len ? g_airBrakeGain : g_airAccelGain;
            sideGain = g_airSideGain;
        }
        force.x = alongGain * (wanted.x - len);
        force.y = sideGain * wanted.y;
        force.z = 0.0f;
        LimitFallSpeed(self, &force);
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
    SetLeapLanding(player, flightTime, landPoint, landVel);
    player->landingPoseSource->velocity.z = player->velocity.z + flightTime * player->gravity.z;
}

// Works out again what the barrel he leaps to can touch, and the one he had before, when that is another.
// Bug: self->barrel still names the old barrel here, so that one goes on ignoring Sly. The new one is worked out again
// once self->barrel names it (SetPlayerState).
static inline void RefreshBarrelContacts(Player* self, Barrel* next)
{
    Barrel* previous = self->barrel;
    if (previous != next) {
        InitContactPairFlags(self->world, next);
        if (previous) {
            InitContactPairFlags(self->world, previous);
        }
    }
}

// The player's control in the air: the stick's steering, and the leaps he makes by himself.
void ControlPlayerInAir(Player* self, PadRecord* pad)
{
    // The stick steers, but he keeps his speed: a stick that asks for less of it, down to a quarter of it
    // backward, does not brake him until airMomentumReleased is set. In the jump's first moments
    // (PLAYER_SUBSTATE_JUMP) the stick alone steers, but for a ledge jump with the stick at rest.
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
    default: {
        Vec4 aim;
        ComputePolarOffset(&aim, self->stickHeading, self->stickLevel * self->airSteerSpeed, 0.0f);
        Vu0::Q(self->headingVelocity) = Vu0::Negate(Vu0::RotateTransposed(self->headingMatrix, Vu0::Q(aim)));
        if ((self->subState != PLAYER_SUBSTATE_JUMP || self->jumpStickPhase == JUMP_STICK_NONE)
            && self->airMomentumReleased == 0) {
            Vec4 dir = self->velocity;
            Vec4 side;
            dir.z = 0.0f;
            f32 speed = NormalizeVector(dir, g_unitXVector);
            f32 along = SplitVectorAlongAxis(&aim, &dir, NULL, &side);
            if (along < speed && speed * -0.25f < along) {
                Vu0::Q(aim) = Vu0::MulAddX(Vu0::Q(side), Vu0::Q(dir), Vu0::Scalar(speed));
            }
        }
        self->airSteerVelocity = aim;
        break;
    }
    }
    // Leap by himself into a barrel or to a leap target point that he is about to pass.
    switch (self->subState) {
    case PLAYER_SUBSTATE_DOUBLE_JUMP:
        if (!(g_doubleJumpLeapDelay[0] < g_gameClock.time - self->subStateStartTime)) {
            return;
        }
        // fall through
    default: {
        Vec4 landPoint;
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
            if (LEAP_SEARCH_RADIUS * LEAP_SEARCH_RADIUS < Vu0::DistanceXYSquared(barrel->worldPos, self->worldPos)) {
                continue;
            }
            if (barrel->worldPos.z + barrel->maxHeightAbove < self->worldPos.z) {
                continue;
            }
            ScorePlayerLanding(self, &self->velocity, barrel, &barrel->worldPos, NULL, &time, &cost, &landPoint, &landVel);
            if (bestCost < cost) {
                continue;
            }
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
            // Only one that he will soon pass near or, while he falls, one that is very near already.
            if ((distance > LEAP_BARREL_RADIUS || segmentParam == 0.0f)
                && (distance > LEAP_BARREL_RADIUS * LEAP_FALLING_RADIUS_SCALE || self->velocity.z > 0.0f)) {
                continue;
            }
            bestBarrel = barrel;
            bestPoint = NULL;
            bestLandPoint = landPoint;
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
            if (LEAP_SEARCH_RADIUS * LEAP_SEARCH_RADIUS < Vu0::DistanceXYSquared(pos, self->worldPos)) {
                continue;
            }
            ScorePlayerLanding(self, &self->velocity, point->parent, &pos, NULL, &time, &cost, &landPoint, &landVel);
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
                && (point->radius * LEAP_FALLING_RADIUS_SCALE < distance || self->velocity.z > 0.0f)) {
                continue;
            }
            bestPoint = point;
            bestBarrel = NULL;
            bestLandPoint = landPoint;
            bestLandVel = landVel;
            bestTime = time;
            bestCost = cost;
        }
        if (bestBarrel && (self->state != PLAYER_STATE_AIR || self->subState != PLAYER_SUBSTATE_BARREL_EXIT)) {
            RefreshBarrelContacts(self, bestBarrel);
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
    MeshFace* faceA = &mesh->faces[edge->face[0]];
    MeshFace* faceB = &mesh->faces[edge->face[1]];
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
    Vu0::Q(edgeDir) = Vu0::Sub(Vu0::Q(verts[edge->v[1]]), Vu0::Q(verts[edge->v[0]]));
    // The edge's horizontal normal (the edge turned a quarter about z), toward the wall's side.
    normal.x = -edgeDir.y;
    normal.y = edgeDir.x;
    FlattenDirection(normal, g_unitXVector);
    if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(normal), Vu0::Q(wall->normal))) < 0.0f) {
        Vu0::Q(normal) = Vu0::Negate(Vu0::Q(normal));
    }
    *outNormal = normal;
    return 1;
}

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
    for (s32 end = 0; end < ARRAY_COUNT(g_ledgeProbeSegments); end += 2) {
        TransformByMatrixWithW(&frame, &g_ledgeProbeSegments[end], 1.0f, &segStart);
        TransformByMatrixWithW(&frame, &g_ledgeProbeSegments[end + 1], 1.0f, &segEnd);
        for (ContactRow* row = self->contacts->head; row; row = row->next) {
            Collider* other = row->other;
            if (other->bodyUntouchable) {
                continue;
            }
            for (Collider* part = other->firstPart(); part; part = part->nextPart()) {
                if (part->partUntouchable) {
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

// Adds the way an edge faces to sum, when it is a ledge that touches Sly's shape.
static inline void AddLedgeEdgeFacing(Collider* self, Collider* part, MeshEdge* edge, u128& sum, s32& found)
{
    Vec4 edgeFacing;
    ColliderSpan spans[2];
    if (ComputeLedgeEdgeNormal(self, part, edge, &edgeFacing) != 0) {
        Vec4* verts = part->meshCopy.verts;
        if (CollectFaceTreeSpans(self->tree.nodes, verts + edge->v[0], verts + edge->v[1], NULL, ARRAY_COUNT(spans), spans) > 0) {
            found = 1;
            sum = Vu0::Add(sum, Vu0::Q(edgeFacing));
        }
    }
}

// Finds the way the ledge at a contact with part faces, from the edges round the feature touched (feature,
// by the ContactKind), and returns whether the ledge can be grabbed.
s32 ComputeLedgeFacing(Collider* self, Collider* part, Vec4* point, s32 kind, MeshFeature feature, Vec4* outFacing)
{
    switch (kind) {
    case CONTACT_KIND_VERTEX_FACE: {
        MeshEdge* vertexEdges[LEDGE_VERTEX_EDGE_MAX];
        Vec4 edgeFacing;
        CollisionMesh* mesh = &part->meshCopy;
        u128 sum = Vu0::Q(g_zeroVector);
        s32 found = 0;
        s32 vertex = feature.vertex - mesh->verts;
        s32 edgeCount = CollectVertexEdges(mesh, &part->tree, vertex, LEDGE_VERTEX_EDGE_MAX, vertexEdges);
        for (s32 i = 0; i < edgeCount; i++) {
            if (ComputeLedgeEdgeNormal(self, part, vertexEdges[i], &edgeFacing)) {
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
            AddLedgeEdgeFacing(self, part, edge, sum, found);
        }
        for (MeshEdge* edge = face->acrossEdges; edge; edge = edge->link) {
            AddLedgeEdgeFacing(self, part, edge, sum, found);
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

// The feature of the other body's mesh that the player touches; side is his own end of the contact.
static inline MeshFeature GetTouchedFeature(const BodyContact* contact, s32 side)
{
    if (side == 0) {
        return contact->featureEnd1;
    }
    return contact->featureEnd0;
}

// Returns the highest contact whose ledge the player can grab, with the side of it he is on and the way the
// ledge faces, or null when there is none and in the first moments of PLAYER_STATE_AIR.
BodyContact* FindPlayerLedgeContact(Player* self, s32* outSide, Vec4* outFacing)
{
    Vec4 facing;
    Vec4 clearPoint;
    if (g_gameClock.time - self->stateStartTime < LEDGE_GRAB_DELAY) {
        return NULL;
    }
    BodyContact* best = NULL;
    for (ContactRow* row = self->contacts->head; row; row = row->next) {
        for (BodyContact* contact = row->head; contact; contact = contact->next) {
            s32 side = self != contact->end[0].body;
            Collider* other = contact->end[1 - side].part;
            Collider* owner = other;
            // The nearest object with a say in it may refuse hanging.
            while (owner && owner->ledgeClass == LEDGE_CLASS_AS_PARENT) {
                owner = (Collider*)owner->parent;
            }
            if (owner && owner->ledgeClass == LEDGE_CLASS_NO_HANG) {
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
                feature = GetTouchedFeature(contact, side);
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
        } else if (self->strafeBlend) {
            next = PLAYER_STATE_STRAFE;
        } else {
            next = PLAYER_STATE_STAND;
        }
    } else {
        next = PLAYER_STATE_STAND;
    }
    return next;
}

#define DIVE_HIT_MAX 32  // mesh hits read per collider

// Sets the velocity of Dive Collection's push on something at pos, away from where he lands.
static inline void SetDivePush(ObjectEvent& ev, const Vec4& pos, const Vec4& landingPoint)
{
    Vu0::Vec away = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(landingPoint));
    Vu0::Set(ev.velocity, Vu0::MulX(Vu0::NormalizeOr(away, Vu0::Vec::Of(g_unitXVector)),
                                    Vu0::Vec::LoadScalar(g_diveLandingPushSpeed)).q);
}

// Dive Collection's landing: hits everything near the ground under the player, and pushes it away from him.
void SendDiveLandingEvents(Player* self)
{
    if (!IsObjectAttached(self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION])) {
        return;
    }
    StartCameraShake(g_camera);
    PushBackMemoryMark();
    s32 count;
    Collider** list;
    s32 i;
    GatherCollidersInSphere(self->world, self, g_diveLandingRadius, &self->worldPos, NULL, NULL, &count, &list);
    for (i = 0; i < count; i++) {
        list[i]->diveGathered = 1;
    }
    ValueRange band;
    band.lo = self->groundContactPoint.z + g_diveLandingHeightBand.lo;
    band.hi = self->groundContactPoint.z + g_diveLandingHeightBand.hi;
    ListWalk walk(&g_aimSpotList.list);
    for (AimSpot* spot = NextInList<AimSpot>(&walk); spot; spot = NextInList<AimSpot>(&walk)) {
        ObjectEvent ev;
        Vec4 pos;
        f32 range = g_diveLandingRadius;
        // A spot of a gathered collider is left to it. Coins are reached from farther off.
        for (PlacedObject* ancestor = spot->parent; ancestor; ancestor = ancestor->parent) {
            if ((ancestor->desc->flags & CLASS_FLAG_COLLIDER) && ((Collider*)ancestor)->diveGathered) {
                goto nextSpot;
            }
            if (IsObjectOfKind(ancestor, CLASS_COIN_PICKUP)) {
                range = g_diveLandingCoinRadius;
            }
        }
        GetObjectWorldPosition(spot, &pos);
        if (range < Vu0::ToFloat(Vu0::LengthXY(Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(self->groundContactPoint))))
            - spot->radius) {
            continue;
        }
        if (pos.z + spot->radius < band.lo || band.hi < pos.z - spot->radius) {
            continue;
        }
        ev.Clear();
        ev.source = self;
        ev.target = spot;
        ev.pos = pos;
        SetDivePush(ev, pos, self->groundContactPoint);
        ev.strength = self->mass * g_diveLandingStrengthPerMass;
        ev.attackMask = ATTACK_KIND_DIVE_LANDING;
        DeliverObjectEvent(&ev, 0, NULL);
    nextSpot:;
    }
    for (i = 0; i < count; i++) {
        Collider* collider = list[i];
        ObjectEvent ev;
        if (!IsObjectAttached(collider)) {
            continue;
        }
        if (collider->isSphere) {
            bool outside = g_diveLandingRadius < Vu0::Distance(collider->worldPos, self->groundContactPoint)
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
        SetDivePush(ev, collider->worldPos, self->groundContactPoint);
        ev.strength = self->mass;
        ev.strength *= g_diveLandingStrengthPerMass;
        ev.attackMask = ATTACK_KIND_DIVE_LANDING;
        DeliverObjectEvent(&ev, 0, NULL);
    }
    for (i = 0; i < count; i++) {
        list[i]->diveGathered = 0;
    }
    PopBackMemoryMark();
}

#define STUCK_CHECK_INTERVAL 1.0f  // seconds in the sub-state before, and between, the checks
#define STUCK_MIN_PUSH_Z -0.1f     // above it, the z of down plus the pushes means the contacts hold Sly up

// The contact's normal, pointing toward the player.
static inline Vu0::Vec ContactNormalFrom(Player* body, BodyContact* contact)
{
    Vu0::Vec normal = Vu0::Vec::Of(contact->normal);
    if (contact->end[0].body != body) {
        normal = Vu0::Negate(normal);
    }
    return normal;
}

// Whether the player is wedged in the air: a second or more into the sub-state, not on any ground now, yet held up by
// what he touches. Looked at once a second.
s32 IsPlayerStuckInAir(Player* self)
{
    Vec4 push;
    ContactRow* row;
    BodyContact* contact;
    s32 contactCount = 0;
    if (g_gameClock.time - self->subStateStartTime < STUCK_CHECK_INTERVAL
        || g_gameClock.time - self->stuckCheckTime < STUCK_CHECK_INTERVAL) {
        return 0;
    }
    self->stuckCheckTime = g_gameClock.time;
    if (self->groundContact != 0) {
        return 0;
    }
    if (self->contacts) {
        for (row = self->contacts->head; row; row = row->next) {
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
    Vu0::Vec down = Vu0::Negate(Vu0::Vec::Of(g_unitZVector));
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
            Vu0::V(push) = Vu0::MulAddX(Vu0::Vec::Of(push), normal, Vu0::Vec::Scalar(*cursor++));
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

// Turns the player in the air. With the cane in use: to what he aims at, else the way the stick is pushed. Otherwise by
// sub-state: to the heading he takes at the sneak target he leaps to, the way of the stick, or the way he moves when that
// is fast.
static inline void TurnPlayerInAir(Player* self)
{
    if (self->caneMode == PLAYER_CANE_MODE_NONE) {
        switch (self->subState) {
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
            ComputePlaceOnSneakPoint(self->sneakPoint, NULL, &self->heading, self->sneakPointPlace);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
            ComputePlaceOnSneakCurve(self->sneakCurve, NULL, &self->heading, self->sneakCurvePos);
            break;
        default:
            if (g_airFaceVelocitySpeed < Vu0::ToFloat(Vu0::LengthXY(Vu0::Q(self->velocity)))) {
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
}

// Lets go of the jump's momentum (ControlPlayerInAir) when the stick is not pushed full at once, or only for a moment; in a
// ledge jump with the stick at rest, when it is first pushed.
static inline void UpdateAirMomentum(Player* self)
{
    switch (self->jumpStickPhase) {
    case JUMP_STICK_WAITING:
        if (self->stickLevel == 1.0f) {
            self->jumpStickPhase = JUMP_STICK_HELD_FULL;
            self->stickFullTime = g_gameClock.time;
        } else if (g_jumpStickFullWindow < g_gameClock.time - self->jumpStartTime) {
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
}

// Takes up a Circle move, a PlayerContextMode, where a leap ends.
static inline void StartPlayerContextMode(Player* self, s32 mode)
{
    self->contextMode = mode;
    SetPlayerState(self, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
}

// Keeps the leap in flight aimed at targetPos, a place in the frame of the target's parent, which may move. targetPos is
// overwritten.
static inline void FollowLeapTarget(Player* self, BaseObject* target, Vec4* targetPos)
{
    Vec4 targetVel = g_zeroVector;
    TransformStateAhead(target->parent, NULL, self->landingPoseSource->endTime - g_gameClock.time, targetPos, NULL, &targetVel,
                        NULL);
    RetargetPlayerLeap(self, *targetPos, targetVel);
}

// Has the player stand or run where he has come down.
static inline void LandPlayer(Player* self)
{
    SetPlayerState(self, ChoosePlayerGroundState(self), PLAYER_SUBSTATE_NONE);
}

// Lands a Dive Collection, unless its clip is past the landing: hits everything near the ground, and goes on with the
// clip from its landing.
static inline void LandDive(Player* self)
{
    f32 markerTime = GetAnimationMarkerTime(self->diveCollectionAnim, DIVE_MARKER_LIFT);
    if (self->stateAnimPlayer->time < markerTime) {
        SendDiveLandingEvents(self);
        SeekAnimationPlayer(self->stateAnimPlayer, ANIM_SEEK_ABSOLUTE, markerTime, self->stateAnimPlayer->speed);
    }
}

// Keeps the leap in flight aimed at the barrel, which may move.
static inline void FollowLeapBarrel(Player* self)
{
    Vec4 targetPos;
    Vec4 targetVel;
    ComputeObjectFrameAhead(self->barrel, NULL, self->landingPoseSource->endTime - g_gameClock.time, &targetPos, NULL,
                            &targetVel, NULL);
    RetargetPlayerLeap(self, targetPos, targetVel);
}

// Updates the player in the air: his facing, a ledge to grab, and how each sub-state ends.
void UpdatePlayerInAir(Player* self)
{
    Vec4 ledgeFacing;
    s32 side;
    TurnPlayerInAir(self);
    UpdateAirMomentum(self);
    BodyContact* hit = FindPlayerLedgeContact(self, &side, &ledgeFacing);
    if (hit) {
        ContactEnd* hitEnd = &hit->end[1 - side];
        Collider* part = hitEnd->part;
        self->ledgeCollider = part;
        TransformPointBetweenFrames(NULL, part, &hitEnd->point, &self->ledgeLocalPoint);
        self->ledgeKind = hit->kind;
        self->ledgeFeature = GetTouchedFeature(hit, side);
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
        } else if (g_jumpSubStateDuration < g_gameClock.time - self->subStateStartTime) {
            if (!(g_padRecord.buttons & PAD_BUTTON_CROSS) && self->jumpStickPhase != JUMP_STICK_NONE) {
                self->airMomentumReleased = 1;
            }
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_JUMP_RISE);
        }
        break;
    case PLAYER_SUBSTATE_JUMP_RISE:
    case PLAYER_SUBSTATE_BARREL_EXIT:
        if (self->groundContact != 0 && g_gameClock.time - self->stateStartTime > AIR_LAND_DELAY) {
            LandPlayer(self);
        } else if (self->velocity.z < 0.0f) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        }
        break;
    case PLAYER_SUBSTATE_LAUNCHED:
        if (self->groundContact != 0 && g_gameClock.time - self->stateStartTime > AIR_LAND_DELAY) {
            LandPlayer(self);
        }
        break;
    case PLAYER_SUBSTATE_FALL:
        if (self->groundContact != 0) {
            LandPlayer(self);
        }
        break;
    case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
        if (g_gameClock.time > self->landingPoseSource->endTime) {
            StartPlayerContextMode(self, PLAYER_CONTEXT_MODE_BARREL);
            break;
        }
        FollowLeapBarrel(self);
        break;
    case PLAYER_SUBSTATE_JUMP_ATTACK:
        if (self->groundContact != 0 && g_gameClock.time - self->subStateStartTime > g_jumpAttackLandDelay) {
            LandPlayer(self);
        }
        break;
    case PLAYER_SUBSTATE_DIVE_COLLECTION:
        if (self->groundContact != 0 && g_diveLandingDelay < g_gameClock.time - self->subStateStartTime) {
            LandDive(self);
        }
        break;
    case PLAYER_SUBSTATE_LEAP_TO_TARGET: {
        if (g_gameClock.time > self->landingPoseSource->endTime) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            break;
        }
        Vec4 targetPos = self->leapTarget->pos;
        FollowLeapTarget(self, self->leapTarget, &targetPos);
        break;
    }
    case PLAYER_SUBSTATE_LEAP_TO_SPIRE: {
        if (g_gameClock.time > self->landingPoseSource->endTime) {
            StartPlayerContextMode(self, PLAYER_CONTEXT_MODE_SPIRE);
            break;
        }
        Vec4 targetPos = self->spire->pos;
        FollowLeapTarget(self, self->spire, &targetPos);
        break;
    }
    case PLAYER_SUBSTATE_LEAP_TO_RAIL: {
        if (g_gameClock.time > self->landingPoseSource->endTime) {
            StartPlayerContextMode(self, PLAYER_CONTEXT_MODE_RAIL);
            break;
        }
        Vec4 targetPos;
        SAMPLE_CURVE_AT_TIME(self->rail->curve, self->railTime, &targetPos, NULL);
        TransformStateAhead(self->rail->parent, NULL, self->landingPoseSource->endTime - g_gameClock.time,
                             &targetPos, NULL, NULL, NULL);
        self->landingPoseSource->pos = targetPos;
        self->landingPoseSource->pos.z += PLAYER_FOOT_DEPTH;
        break;
    }
    case PLAYER_SUBSTATE_LEAP_TO_POINT: {
        if (g_gameClock.time > self->landingPoseSource->endTime) {
            StartPlayerContextMode(self, self->sneakPoint->sneakMode);
            break;
        }
        Vec4 targetPos;
        ComputePlaceOnSneakPoint(self->sneakPoint, &targetPos, NULL, self->sneakPointPlace);
        TransformPointBetweenFrames(NULL, self->sneakPoint->parent, &targetPos, &targetPos);
        FollowLeapTarget(self, self->sneakPoint, &targetPos);
        break;
    }
    case PLAYER_SUBSTATE_LEAP_TO_CURVE: {
        if (g_gameClock.time > self->landingPoseSource->endTime) {
            StartPlayerContextMode(self, self->sneakCurve->sneakMode);
            break;
        }
        Vec4 targetPos;
        ComputePlaceOnSneakCurve(self->sneakCurve, &targetPos, NULL, self->sneakCurvePos);
        TransformPointBetweenFrames(NULL, self->sneakCurve->parent, &targetPos, &targetPos);
        FollowLeapTarget(self, self->sneakCurve, &targetPos);
        break;
    }
    case PLAYER_SUBSTATE_LEAP_TO_HOOK: {
        StoredPoseSource* landing = self->landingPoseSource;
        if (landing->endTime < g_gameClock.time) {
            SetPlayerState(self, PLAYER_STATE_SWING, PLAYER_SUBSTATE_SWING);
        } else {
            ScorePlayerGrabLeap(self, self->swingHook->parent, landing->endTime - g_gameClock.time,
                                &self->swingHook->pos, NULL, &landing->pos, &landing->velocity);
        }
        break;
    }
    case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
        if (self->landingPoseSource->endTime < g_gameClock.time) {
            SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_GRAB);
        }
        break;
    case PLAYER_SUBSTATE_DOUBLE_JUMP:
        if (self->groundContact != 0) {
            LandPlayer(self);
        }
        break;
    }
    // A leap to a target whose arc now needs too great a change of velocity is abandoned for a fall.
    switch (self->subState) {
    case PLAYER_SUBSTATE_LEAP_TO_TARGET:
    case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
    case PLAYER_SUBSTATE_LEAP_TO_RAIL:
    case PLAYER_SUBSTATE_LEAP_TO_CURVE:
    case PLAYER_SUBSTATE_LEAP_TO_POINT:
    case PLAYER_SUBSTATE_LEAP_TO_HOOK:
    case PLAYER_SUBSTATE_LEAP_TO_CLIMB: {
        Vec4 startAccel;
        Vec4 endAccel;
        f32 remaining = self->landingPoseSource->endTime - g_gameClock.time + g_gameClock.dt;
        EvaluateHermiteVectorSegment(remaining, 0.0f, 1.0f, &self->pos, &self->velocity,
                                     &self->landingPoseSource->pos, &self->landingPoseSource->velocity,
                                     NULL, NULL, &startAccel);
        EvaluateHermiteVectorSegment(remaining, remaining, 1.0f, &self->pos, &self->velocity,
                                     &self->landingPoseSource->pos, &self->landingPoseSource->velocity,
                                     NULL, NULL, &endAccel);
        if (g_leapMaxVelocityChange < (Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(startAccel)))
                                       + Vu0::ToFloat(Vu0::Length(Vu0::Q(endAccel))))
            * (remaining * 0.5f)) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        }
        break;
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
    // Both branches are the same.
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
    velocity->z = ClampBetween(g_leapLaunchRiseCurve.Eval(velocity->z), g_leapLaunchRiseRange[0], g_leapLaunchRiseRange[1]);
    velocity->z = MaxF(velocity->z, self->velocity.z);
}

// The velocity of a double jump: a fixed speed upward, less the speed of a fall, and never slower than he
// already rises.
void ComputeDoubleJumpVelocity(PlacedObject* self, Vec4* velocity)
{
    *velocity = self->velocity;
    velocity->z = g_doubleJumpRiseRange.Limit(g_doubleJumpRiseCurve.Eval(velocity->z));
    velocity->z = MaxF(velocity->z, self->velocity.z);
}
