// SPDX-License-Identifier: CC0-1.0
// From 0x17D248 to 0x17FE00: the player's mode 2 (StepPlayerInAir, ControlPlayerInAir,
// UpdatePlayerInAir) with its ledge contacts and jump velocities, then the point objects' list.
// Its name is ours, after the player's mode 2, which holds nearly all of its code.
#include "common.h"
#include "game_clock.h"
#include "attack_kind.h"
#include "pickup.h"
#include "player_state.h"
#include "pad_record.h"
#include "asm_functions.h"
#include "point_object.h"
#include "collider.h"
#include "globals.h"
#include "shapes.h"
#include "placed_object.h"
#include "asm_func.h"
#include "fpu.h"
#include "vu0.h"
#include "object_event.h"
#include "list_iter.h"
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
#include "functions/player_state2.h"
#include "functions/player_target.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/target_lists.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/world_contacts.h"
#include "functions/zone_collider.h"
#include "attachment.h"
#include "mesh_collision.h"
#include "listed_collision_part.h"
#include "path_curve_object.h"
#include "functions/curve_segment.h"
#include "functions/heap.h"

// From 0x17D248 to colored_triangle_set: player helpers in VU0 code, the probe test TestProbeSegmentsAgainstColliders, and the
// point-object list of class 0x80. Its .data runs from 0x263E50 to 0x264094 (tuning floats the
// VU0 functions read, vectors, the probe segments and the list head g_pointObjects); its
// .rodata from 0x24B060 to 0x24B164 is the jump tables of its VU0 functions.

extern f32 g_contactSideSigns[];
extern u16 D_00262D18;  // a pad button mask (PAD_BUTTON_*): with Cross set the jump keeps steering [inference: the held buttons]

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

f32 g_jumpSubStateDuration = 0.150000006f;
f32 g_airFaceVelocitySpeed = 300.0f;
f32 g_airAccelGain = 2.5f;
f32 g_airBrakeGain = 3.5f;
f32 g_airSideGain = 2.5f;
f32 g_jumpAirAccelGain = 60.0f;
f32 g_jumpAirBrakeGain = 20.0f;
f32 g_jumpAirSideGain = 10.0f;
f32 g_jumpStickFullWindow = 0.0700000003f;
f32 g_jumpStickTapDuration = 0.300000012f;
f32 g_airFallSpeedLimit = -750.0f;
f32 g_airFallLimitGain = 5.0f;
f32 g_jumpKind1SpeedBase = 700.0f;
f32 g_jumpApexHeight = 245.0f;
f32 g_jumpKind3SpeedBase = 900.0f;
f32 g_jumpKind4SpeedBase = 800.0f;
f32 g_launchedVelocityGain[4] = { 0.0f, 5.0f, 0.0f, 0.0f };
f32 g_diveCollectionVelocityGain[4] = { 0.0f, 10.0f, 0.0f, 0.0f };
f32 g_doubleJumpLeapDelay[4] = { 0.400000006f, 0.0f, 0.0f, 0.0f };
// The 22 segment ends TestProbeSegmentsAgainstColliders transforms; TransformByMatrixWithW loads each whole (lqc2).
Vec4 g_probeSegmentEndpoints[22] = {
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
f32 g_coinSearchRadius = 500.0f;
f32 g_diveLandingPushSpeed = 1000.0f;
f32 g_diveLandingStrengthPerMass = 3000.0f;
f32 g_diveLandingHeightBand[2] = { -150.0f, 150.0f };
f32 g_jumpAttackLandDelay = 0.349999994f;
f32 g_diveLandingDelay = 0.349999994f;
f32 g_leapMaxVelocityChange[2] = { 10000.0f, 0.0f };
f32 g_upwardBoostCurve[4] = { 682.0f, 0.5f, 0.0f, 0.0f };
f32 g_upwardBoostRange[4] = { -3.40282347e+38f, 682.0f, 0.0f, 0.0f };
f32 g_upwardBoostUnitSlopeCurve[4] = { 682.0f, 1.0f, 0.0f, 0.0f };
f32 g_upwardBoostUnitSlopeRange[2] = { -3.40282347e+38f, 682.0f };
// size: list head of three words, link offset at +8 (0x50)
ObjectList g_pointObjects = {0};

// The markers of the Dive Collection animation (Player::markerAnim) that StepPlayerInAir and
// UpdatePlayerInAir read.
#define DIVE_MARKER_REST 0x1BA  // until it: hold still in the air
#define DIVE_MARKER_LIFT 0x1BB  // until it: float against gravity; at it, land the dive
#define AIR_MIN_STICK_LEVEL 0.0001f  // a stick level above it steers
// ControlPlayerInAir's leap targets.
#define LEAP_SEARCH_RADIUS 600.0f    // on the ground plane
#define LEAP_MAX_COST 1500.0f        // the worst ScorePlayerTargetPlacement score taken
#define LEAP_LOOKAHEAD_TIME 0.25f    // how far ahead Sly's own motion is followed

// vec made a unit vector, or the fallback when shorter than 1e-4; its length.
static inline u128 NormalizeVectorOr(Vec4& vec, const Vec4& fallback)
{
    u128 len = Vu0::Length(Vu0::Q(vec));
    if (Vu0::ToFloat(len) < 0.0001f) {
        vec = fallback;
    } else {
        Vu0::Q(vec) = Vu0::DivX(Vu0::Q(vec), len);
    }
    return len;
}

// The step of PLAYER_STATE_AIR (each frame): turns toward the heading matrix, then by sub-state:
// LAUNCHED steers toward the stick's target position, DIVE_COLLECTION holds the player up against
// gravity until a marker of its animation and then steers to rest, the leaps do nothing more, and
// the others push toward the stick's wanted ground velocity, capping the fall speed.
void StepPlayerInAir(Player* self)
{
    Vec4 work;
    Vec4 wanted;
    TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnGain);
    switch (self->subState) {
    // Launched: steer toward the stick's push added to the launch direction.
    case PLAYER_SUBSTATE_LAUNCHED:
        if (AIR_MIN_STICK_LEVEL < self->stickLevel) {
            ComputePolarOffset((Vec3*)&work, self->stickHeading, self->stickLevel * self->jumpSpeed, 0.0f);
            Vu0::Q(wanted) = Vu0::Add(Vu0::Q(self->steerDirection), Vu0::Q(work));
            wanted.z = self->velocity.z;
            SteerColliderTowardPosition(self, 0, 0, &wanted, g_launchedVelocityGain, g_gameClock.dt);
        }
        break;
    // Dive collection: float against gravity until the lift marker, stop until the rest marker.
    case PLAYER_SUBSTATE_DIVE_COLLECTION: {
        f32 restUntil = GetAnimationMarkerTime((Animation*)self->markerAnim, DIVE_MARKER_REST);
        f32 liftUntil = GetAnimationMarkerTime((Animation*)self->markerAnim, DIVE_MARKER_LIFT);
        if (((AnimationPlayer*)self->stateAnimPlayer)->time < liftUntil) {
            Vu0::Q(work) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Scalar(-1.0f));
            AddColliderForce(self, &work);
        }
        if (((AnimationPlayer*)self->stateAnimPlayer)->time < restUntil) {
            wanted = g_zeroVector;
        } else {
            Vu0::Q(wanted) = Vu0::FromFloats(0.0f, 0.0f, self->velocity.z);
        }
        SteerColliderTowardPosition(self, 0, 0, &wanted, g_diveCollectionVelocityGain, g_gameClock.dt);
        break;
    }
    // The leaps fly their own arcs.
    case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
    case PLAYER_SUBSTATE_LEAP_TO_TARGET:
    case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
    case PLAYER_SUBSTATE_LEAP_TO_RAIL:
    case PLAYER_SUBSTATE_LEAP_TO_CURVE:
    case PLAYER_SUBSTATE_LEAP_TO_POINT:
    case PLAYER_SUBSTATE_LEAP_TO_HOOK:
    case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
        break;
    // Jump or fall: in the frame of the horizontal velocity, brake or accelerate along it and
    // push sideways toward the stick's wanted velocity; cap the fall speed.
    default: {
        if (self->entryQueue != 0) {
            break;
        }
        Vec4 force;
        Mat3 basis;
        Vec4 worldForce;
        work = self->velocity;
        work.z = 0.0f;
        // The unit direction of the horizontal velocity (+X when still) and its speed; written out
        // because NormalizeVectorOr here orders the rodata literal differently.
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
        f32 along;
        if (self->subState == PLAYER_SUBSTATE_JUMP) {
            if (wanted.x < len) {
                alongGain = g_jumpAirBrakeGain;
            } else {
                alongGain = g_jumpAirAccelGain;
            }
            sideGain = g_jumpAirSideGain;
            along = wanted.x;
        } else {
            if (wanted.x < len) {
                alongGain = g_airBrakeGain;
            } else {
                alongGain = g_airAccelGain;
            }
            sideGain = g_airSideGain;
            along = wanted.x;
        }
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

#define LEAP_AIM_RAISE 75.0f  // a leap aims this far above its target point

// Records the leap in the self pose source: when it lands, the aim point (raised 75) and the
// velocity on landing.
static inline void StartPlayerLeap(Player* player, f32 flightTime, const Vec4& aim, const Vec4& land)
{
    ((OwnerSnapshotAttachment*)player->selfPoseSource)->time = g_gameTime + flightTime;
    ((OwnerSnapshotAttachment*)player->selfPoseSource)->pos = aim;
    ((OwnerSnapshotAttachment*)player->selfPoseSource)->pos.z += LEAP_AIM_RAISE;
    ((OwnerSnapshotAttachment*)player->selfPoseSource)->vec = land;
    ((OwnerSnapshotAttachment*)player->selfPoseSource)->vec.z = player->velocity.z + flightTime * player->gravity.z;
}

// The square of the distance from from to to on the ground plane.
static inline f32 GroundDistanceSquared(const Vec4& from, const Vec4& to)
{
    Vu0::Vec diff = Vu0::Sub(Vu0::Vec::Of(from), Vu0::Vec::Of(to));
    return Vu0::ToFloat(Vu0::DotXY(diff.q, diff.q));
}

// The smaller of two floats.
static inline f32 MinF(f32 first, f32 second) { return first <? second; }

// The pad control of PLAYER_STATE_AIR: sets the heading velocity from the stick (heading, level, jump
// speed), keeping the current ground speed when the stick leans against it in some sub-states. In
// the sub-states that may leap it looks for the cheapest target (a score of 1500 or less) among the
// parts and point objects within 600 units and leaps at it (PLAYER_SUBSTATE_LEAP_INTO_BARREL for a
// part, PLAYER_SUBSTATE_LEAP_TO_TARGET for a point).
void ControlPlayerInAir(Player* self, PadRecord* pad)
{
    Vec4 aim;
    // Steer from the stick, except during the leaps and the attack moves; a push against the
    // current motion keeps the ground speed instead of braking.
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
        ComputePolarOffset((Vec3*)&aim, self->stickHeading, self->stickLevel * self->jumpSpeed, 0.0f);
        Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::RotateTransposed(self->headingMatrix, Vu0::Q(aim)), Vu0::Scalar(-1.0f));
        if ((self->subState != PLAYER_SUBSTATE_JUMP || self->jumpStickPhase == 3) && self->steerKeepsDirection == 0) {
            Vec4 dir;
            Vec4 side;
            dir = self->velocity;
            dir.z = 0.0f;
            f32 speed = Vu0::ToFloat(NormalizeVectorOr(dir, g_unitXVector));
            f32 along = SplitVectorAlongAxis(&aim, &dir, 0, &side);
            if (along < speed && speed * -0.25f < along) {
                Vu0::Q(aim) = Vu0::MulAddX(Vu0::Q(side), Vu0::Q(dir), Vu0::Scalar(speed));
            }
        }
        self->steerDirection = aim;
        break;
    }
    // Look for the cheapest leap target (barrel parts, then point objects within 600) that
    // Sly's own motion over the next quarter second brings within reach.
    switch (self->subState) {
    case PLAYER_SUBSTATE_DOUBLE_JUMP:
        if (!(g_doubleJumpLeapDelay[0] < g_gameTime - self->subStateStartTime)) {
            return;
        }
    case PLAYER_SUBSTATE_JUMP_RISE:
    case PLAYER_SUBSTATE_FALL:
    case PLAYER_SUBSTATE_BARREL_EXIT:
    default: {
        Vec4 bestAim;
        Vec4 land;
        Vec4 bestLand;
        ListFrame frame;                // the list walks' frame: retail leaves its 16 bytes at 0x50 untouched
        ListedCollisionPart* bestPart = 0;
        TargetFindingPoint* bestPoint = 0;
        f32 bestCost = LEAP_MAX_COST;
        f32 bestTime;
        f32 time;
        f32 cost;
        for (ListedCollisionPart* part = (ListedCollisionPart*)g_partList.head; part != 0; part = *(ListedCollisionPart**)&part->listLink) {
            if (LEAP_SEARCH_RADIUS * LEAP_SEARCH_RADIUS < GroundDistanceSquared(part->worldPos, self->worldPos)) {
                continue;
            }
            if (part->worldPos.z + part->maxHeightAbove < self->worldPos.z) {
                continue;
            }
            ScorePlayerTargetPlacement(self, &self->velocity, part, &part->worldPos, 0, &time, &cost, &aim, &land);
            if (bestCost < cost) {
                continue;
            }
            // Keep it only when Sly's motion relative to the part over the look-ahead passes within
            // 100 of it (25 while still rising). The closest-approach test is repeated for the point
            // objects below: a shared inline helper (own locals or the caller's) moves the frame.
            Vec4 relPos;
            Vec4 relVel;
            Vec4 relEnd;
            f32 segmentParam;
            f32 distance;
            Vu0::Q(relPos) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(part->pos));
            Vu0::Q(relVel) = Vu0::Sub(Vu0::Q(self->velocity), Vu0::Q(part->velocity));
            Vu0::Q(relEnd) = Vu0::MulAddX(Vu0::Q(relPos), Vu0::Q(relVel), Vu0::Scalar(MinF(LEAP_LOOKAHEAD_TIME, time)));
            relPos.z = relEnd.z = 0.0f;
            MeasurePointToSegment((Vec4*)&g_zeroVector, &relPos, &relEnd, &segmentParam, &distance);
            if ((100.0f < distance || segmentParam == 0.0f) && (25.0f < distance || 0.0f < self->velocity.z)) {
                continue;
            }
            bestPart = part;
            bestPoint = 0;
            bestAim = aim;
            bestLand = land;
            bestTime = time;
            bestCost = cost;
        }
        for (TargetFindingPoint* point = (TargetFindingPoint*)g_pointObjects.head; point != 0; point = *(TargetFindingPoint**)&point->link) {
            Vec4 pos;
            Vec4 vel;
            Vec4 relPos;
            Vec4 relVel;
            Vec4 unusedDir;                 // a local the original declared and never used: retail leaves its 16-byte slot at 0xA0 untouched
            Vec4 relEnd;
            f32 segmentParam;
            f32 distance;
            ConvertPositionToWorld(point, &pos);
            if (LEAP_SEARCH_RADIUS * LEAP_SEARCH_RADIUS < GroundDistanceSquared(pos, self->worldPos)) {
                continue;
            }
            ScorePlayerTargetPlacement(self, (Vec4*)&self->velocity, point->parent, &pos, 0, &time, &cost, &aim, &land);
            if (bestCost < cost) {
                continue;
            }
            ComputeObjectMotionInFrame((PlacedObject*)point->parent, 0, &pos, &vel, 0, 0, 0);
            Vu0::Q(relPos) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(pos));
            Vu0::Q(relVel) = Vu0::Sub(Vu0::Q(self->velocity), Vu0::Q(vel));
            Vu0::Q(relEnd) = Vu0::MulAddX(Vu0::Q(relPos), Vu0::Q(relVel), Vu0::Scalar(MinF(LEAP_LOOKAHEAD_TIME, time)));
            relPos.z = relEnd.z = 0.0f;
            MeasurePointToSegment((Vec4*)&g_zeroVector, &relPos, &relEnd, &segmentParam, &distance);
            if ((distance > point->radius || segmentParam == 0.0f) && (point->radius * 0.25f < distance || 0.0f < self->velocity.z)) {
                continue;
            }
            bestPoint = point;
            bestPart = 0;
            bestAim = aim;
            bestLand = land;
            bestTime = time;
            bestCost = cost;
        }
        if (bestPart != 0) {
            if (self->state != PLAYER_STATE_AIR || self->subState != PLAYER_SUBSTATE_BARREL_EXIT) {
                void* held = self->heldObject;
                if (held != bestPart) {
                    InitContactPairFlags(self->world, bestPart);
                    if (held != 0) {
                        InitContactPairFlags(self->world, (Collider*)held);
                    }
                }
                StartPlayerLeap(self, bestTime, bestAim, bestLand);
                self->heldObject = bestPart;
                SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_LEAP_INTO_BARREL);
                return;
            }
        }
        if (bestPoint != 0) {
            StartPlayerLeap(self, bestTime, bestAim, bestLand);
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

#define LEDGE_FLOOR_NORMAL_Z 0.7f       // a face whose normal z exceeds it is a floor
#define LEDGE_WALL_NORMAL_Z 0.55f       // a face whose normal z is below it is a wall

// An edge of a mesh as the ledge test reads it: the two vertices it joins and the two faces it lies
// between.
struct MeshEdgePair {
    s16 vertA;
    s16 vertB;
    s16 faceA;
    s16 faceB;
};

// For a mesh edge between a floor face (normal z over 0.7) and a wall face (under 0.55), gives in
// *offset the edge's horizontal unit normal turned to the side the wall face faces, and 1; any
// other edge gives 0.
s32 ComputeLedgeEdgeOffset(void* unused, Collider* collider, MeshEdgePair* edge, Vec4* offset)
{
    CollisionMesh* mesh = &collider->meshCopy;
    MeshFace* faces = (MeshFace*)mesh->faces;
    MeshFace* faceA = &faces[edge->faceA];
    MeshFace* faceB = &faces[edge->faceB];
    MeshFace* flat;
    if (LEDGE_FLOOR_NORMAL_Z < faceA->normal.z && faceB->normal.z < LEDGE_WALL_NORMAL_Z) {
        flat = faceB;
    } else if (faceA->normal.z < LEDGE_WALL_NORMAL_Z && LEDGE_FLOOR_NORMAL_Z < faceB->normal.z) {
        flat = faceA;
    } else {
        return 0;
    }
    Vec4* verts = (Vec4*)mesh->verts;
    Vec4 edgeDir;
    Vec4 normal;
    u128 endB = Vu0::Q(verts[edge->vertB]);
    u128 endA = Vu0::Q(verts[edge->vertA]);
    Vu0::Q(edgeDir) = Vu0::Sub(endB, endA);
    // The edge's horizontal normal (the edge turned a quarter about z), toward the wall's side.
    normal.z = 0.0f;
    normal.y = edgeDir.x;
    normal.x = -edgeDir.y;
    Vu0::Set(normal, Vu0::NormalizeOr(Vu0::Q(normal), Vu0::Q(g_unitXVector)));
    if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(normal), Vu0::Q(flat->normal))) < 0.0f) {
        Vu0::Q(normal) = Vu0::MulX(Vu0::Q(normal), Vu0::Scalar(-1.0f));
    }
    *offset = normal;
    return 1;
}

// The stack frame of TestProbeSegmentsAgainstColliders: the probe's frame and one segment's spans.
struct ProbeScratch {
    Quad16 direction;   // 0x00: the probe's forward axis, then its two perpendiculars
    Vec4 side[2];       // 0x10
    Quad16 frame[4];    // 0x30: the matrix placing the probe at the ledge point
    Vec4 segStart;      // 0x70: the segment's ends in the world
    Vec4 segEnd;        // 0x80
    ColliderSpan span;  // 0x90: the first span a part gives the segment
};
typedef char check_ProbeScratch[sizeof(ProbeScratch) == 0x100 ? 1 : -1];

#define PROBE_SEGMENT_COUNT 11          // pairs of ends in g_probeSegmentEndpoints
#define PROBE_BLOCKING_SEGMENTS 2       // the first ones (straight ahead) must meet nothing

// Probes the surroundings of a ledge point: builds a frame at point from the direction in src and
// tests eleven fixed segments of it (g_probeSegmentEndpoints) against the contacted objects' parts.
// Gives 1 when at least two segments meet a floor (normal z over 0.7) and none of the first two
// (nor one starting inside a part) meets anything; otherwise 0.
s32 TestProbeSegmentsAgainstColliders(Collider* self, void* point, Quad16* src)
{
    ProbeScratch scratch __attribute__((aligned(16)));
    scratch.direction = *src;
    s32 floorHits = 0;
    BuildPerpendicularPair((Vec4*)&scratch.direction, scratch.side, &g_unitZVector, &g_unitZVector);
    BuildMatrixFromRotationAndTranslation((const Vec4*)point, (const Mat3*)&scratch.direction, (Mat4A*)scratch.frame);
    for (s32 end = 0; (u32)end < PROBE_SEGMENT_COUNT * 2; end += 2) {
        TransformByMatrixWithW(scratch.frame, &g_probeSegmentEndpoints[end], 1.0f, &scratch.segStart);
        TransformByMatrixWithW(scratch.frame, &g_probeSegmentEndpoints[end + 1], 1.0f, &scratch.segEnd);
        // Against every part of every object Sly touches, but the untouchable ones.
        for (ContactRow* row = self->contacts->head; row; row = row->next) {
            Collider* other = row->other;
            if (other->colliderFlags & COLLIDER_FLAG_BODY_UNTOUCHABLE) {
                continue;
            }
            for (Collider* part = (Collider*)other->parts.head; part; part = (Collider*)part->partLink.next) {
                if (part->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
                    continue;
                }
                if (CollectColliderSpans(part, &scratch.segStart, &scratch.segEnd, 1, &scratch.span) > 0) {
                    if (end < PROBE_BLOCKING_SEGMENTS * 2) return 0;
                    if (scratch.span.time[0] == 0.0f) return 0;
                    if (LEDGE_FLOOR_NORMAL_Z < ((Vec4*)&scratch.span.q[2])->z) floorHits++;
                }
            }
        }
    }
    return floorHits >= 2;
}

struct EdgeNode : MeshEdgePair {
    EdgeNode* nextInFirst;
    EdgeNode* nextInSecond;
};

struct EdgeGroup {
    u8 pad00[8];
    f32 normalZ;
    u8 padC[8];
    EdgeNode* firstEdges;
    EdgeNode* secondEdges;
};

#define LEDGE_VERTEX_EDGE_MAX 0x40  // the most edges gathered around a contact's vertex

// The stack frame of ComputeLedgeOffsetForContact: the edges around a vertex, or one edge's ledge
// offset and the span its test gives.
union LedgeScratch {
    MeshEdgePair* vertexEdges[LEDGE_VERTEX_EDGE_MAX];
    struct {
        Vec4 edgeOffset;
        ColliderSpan span;
    };
};
typedef char check_LedgeScratch[sizeof(LedgeScratch) == 0x100 ? 1 : -1];

// Adds to sum the ledge offset of a face group's edge whose segment meets Sly's tree, setting found.
static inline void AddGroupEdgeOffset(Collider* self, Collider* part, EdgeNode* edge, LedgeScratch& scratch, u128& sum, s32& found)
{
    if (ComputeLedgeEdgeOffset(self, part, edge, &scratch.edgeOffset) != 0) {
        Vec4* verts = (Vec4*)part->meshCopy.verts;
        if (CollectTreeNodeSpans(self->tree.nodes, verts + edge->vertA, verts + edge->vertB, 0, 2, &scratch.span) > 0) {
            found = 1;
            sum = Vu0::Add(sum, Vu0::Q(scratch.edgeOffset));
        }
    }
}

// Works out in *offset the horizontal direction away from a ledge for a contact on part, by the
// contact's kind: a vertex against a face sums the ledge edges on that vertex, two crossing edges
// take that edge's, and an edge against a face sums the ledge edges of its face group whose
// segment meets Sly's tree. Then it tests the probe segments at the point
// (TestProbeSegmentsAgainstColliders) and gives 1 when the ledge is usable.
s32 ComputeLedgeOffsetForContact(Collider* self, Collider* part, Vec4* point, s32 kind, void* feature, Vec4* offset)
{
    LedgeScratch scratch __attribute__((aligned(16)));
    Vec4 edgeOffset;
    switch (kind) {
    case CONTACT_KIND_VERTEX_FACE: {
        CollisionMesh* mesh = &part->meshCopy;
        u128 sum = Vu0::Q(g_zeroVector);
        s32 found = 0;
        s32 vertex = (Vec4*)feature - (Vec4*)mesh->verts;
        s32 edgeCount = CollectEntriesForKey((KeyedPointSet*)mesh, (KeyedPointSet*)&part->tree, vertex, LEDGE_VERTEX_EDGE_MAX, (KeyedEdge**)scratch.vertexEdges);
        for (s32 i = 0; i < edgeCount; i++) {
            if (ComputeLedgeEdgeOffset(self, part, scratch.vertexEdges[i], &edgeOffset) != 0) {
                found = 1;
                sum = Vu0::Add(sum, Vu0::Q(edgeOffset));
            }
        }
        if (found == 0) {
            return 0;
        }
        Vu0::Q(*offset) = Vu0::NormalizeOr(sum, Vu0::Q(g_unitXVector));
        break;
    }
    case CONTACT_KIND_EDGE_EDGE:
        if (ComputeLedgeEdgeOffset(self, part, (MeshEdgePair*)feature, offset) == 0) {
            return 0;
        }
        break;
    case CONTACT_KIND_EDGE_FACE: {
        EdgeGroup* group = (EdgeGroup*)feature;
        if (group->normalZ < LEDGE_FLOOR_NORMAL_Z) {
            return 0;
        }
        u128 sum = Vu0::Q(g_zeroVector);
        s32 found = 0;
        // The group's edges sit on two chained lists.
        for (EdgeNode* edge = group->firstEdges; edge != 0; edge = edge->nextInFirst) {
            AddGroupEdgeOffset(self, part, edge, scratch, sum, found);
        }
        for (EdgeNode* edge = group->secondEdges; edge != 0; edge = edge->nextInSecond) {
            AddGroupEdgeOffset(self, part, edge, scratch, sum, found);
        }
        if (found == 0) {
            return 0;
        }
        Vu0::Q(*offset) = Vu0::NormalizeOr(sum, Vu0::Q(g_unitXVector));
        break;
    }
    default:
        break;
    }
    return TestProbeSegmentsAgainstColliders(self, point, (Quad16*)offset);
}

// The ledge class of Collider::colliderFlags (a 4-bit field): the nearest owner with one set
// decides; class 2 refuses hanging [inference: no hanging from it].
#define COLLIDER_LEDGE_CLASS_MASK (0xFULL << 36)
#define COLLIDER_LEDGE_CLASS_NO_HANG (2ULL << 36)
#define COLLIDER_STATE_BIT_2 2       // Collider::stateBits: unless both bodies have it the contact is reported (no C code sets it)
#define LEDGE_GRAB_DELAY 0.15f       // no grab this soon after entering the state

// Looks for a contact the player could grab as a ledge (not in the first 0.15 s of the state): of
// its vertex, edge and face contacts it keeps the highest one with a usable ledge
// (ComputeLedgeOffsetForContact) that the player is not moving away from and whose point is not
// just inside the other tree. Gives it with the side in *outEnd and the offset in *outPos, or null.
BodyContact* FindPlayerLedgeContact(Player* self, s32* outEnd, Vec4* outPos)
{
    Vec4 offset;
    Vec4 clearPoint;
    BodyContact* contact;
    if (g_gameTime - self->stateStartTime < LEDGE_GRAB_DELAY) {
        return 0;
    }
    BodyContact* best = 0;
    for (ContactRow* row = self->contacts->head; row != 0; row = row->next) {
        for (contact = row->head; contact != 0; contact = contact->next) {
            s32 side = (Collider*)self != contact->end[0].body;
            Collider* other = contact->end[1 - side].part;
            Collider* owner = other;
            // Skip objects whose nearest owner with a ledge class refuses hanging.
            while (owner != 0 && (owner->colliderFlags & COLLIDER_LEDGE_CLASS_MASK) == 0) {
                owner = (Collider*)owner->parent;
            }
            if (owner != 0 && (owner->colliderFlags & COLLIDER_LEDGE_CLASS_MASK) == COLLIDER_LEDGE_CLASS_NO_HANG) {
                continue;
            }
            s32 feature;
            // The contact's ledge feature (vertex, edge or face) on the other side.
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
            if (ComputeLedgeOffsetForContact(self, other, &contact->end[1 - side].point, contact->kind, (void*)feature, &offset) == 0) {
                continue;
            }
            if ((self->stateBits & COLLIDER_STATE_BIT_2) == 0 || (contact->end[1 - side].body->stateBits & COLLIDER_STATE_BIT_2) == 0) {
                NotifyContactEnds(self->world, 1, &contact);
            }
            // Not while moving up away from it, nor where the space above and behind is solid.
            if (0.0f < g_contactSideSigns[side] * contact->relativeVelocity.z) {
                continue;
            }
            Vu0::Q(clearPoint) = Vu0::MulAddX2(Vu0::Vec::Of(contact->end[1 - side].point), Vu0::Vec::Of(offset), Vu0::Vec::Scalar(-g_ledgeClearanceBack),
                                      Vu0::Vec::Of(g_unitZVector), Vu0::Vec::ScalarAtCall(g_ledgeClearanceHeight)).q;
            if (FindPlaneTreeNodeForPoint(&clearPoint, other->tree.nodes) != 0) {
                continue;
            }
            if (best == 0 || !(contact->end[1 - side].point.z < best->end[1 - side].point.z)) {
                *outEnd = side;
                *outPos = offset;
                best = contact;
            }
        }
    }
    return best;
}

// The ground state to go to when a move ends: PLAYER_STATE_STAND with the stick at rest; with it
// pushed, PLAYER_STATE_RUN when the six-way blend is set, PLAYER_STATE_WALK_EIGHT_WAY when only the
// eight-way one is, else PLAYER_STATE_STAND.
s32 ChoosePlayerNextState(Player* self)
{
    s32 next;
    if (0.0f < self->stickLevel) {
        if (self->sixWayBlend != 0) {
            next = PLAYER_STATE_RUN;
        } else {
            next = self->eightWayBlend ? PLAYER_STATE_WALK_EIGHT_WAY : PLAYER_STATE_STAND;
        }
    } else next = PLAYER_STATE_STAND;
    return next;
}

// A hit CollectMeshHits gives (0x30 bytes): its point first.
struct MeshPointHit {
    Vec4 point;
    u8 pad10[0x30 - 0x10];
};

// A walk of a list that RemoveFromList keeps valid: the frame is pushed on g_activeListFrames
// (list_iter.h) and each step reads the next item through the link (as effect_spawner.cpp's).
struct BeginListWalkFromFrame {
    static void Of(ListFrame* it, ObjectList* list)
    {
        it->list = list;
        it->link = (u8*)list;
        it->offset = ((ObjectList*)it->list)->offset;
        it->prev = g_activeListFrames;
        g_activeListFrames = it;
    }
};

template <class T> struct NextInList {
    static T* Of(ListFrame* it)
    {
        T* item = *(T**)it->link;
        it->link = (u8*)item + it->offset;
        return item;
    }
};

// vec made unit length, or fallback when vec is shorter than 0.0001, over vector values (as
// effect_spawner.cpp's): this function's search loop leaves cse2 a jump to change, so jump.c runs
// again after it and would turn the u128 NormalizeOr's arms into a preset of the fallback
// (docs/toolchain/conditional-moves.md); the copies of the vector values keep the arms.
static inline Vu0::Vec NormalizedOr(Vu0::Vec vec, Vu0::Vec fallback)
{
    u128 len = Vu0::Length(vec.q);
    if (Vu0::ToFloatMoved(len) < 0.0001f) {
        return fallback;
    }
    Vu0::Vec result;
    result.q = Vu0::DivX(vec.q, len);
    return result;
}

// SendDiveLandingEvents' mark on the colliders it gathered (Collider::colliderFlags), cleared before it returns.
#define COLLIDER_FLAG_DIVE_GATHERED (1ULL << 62)
#define DIVE_HIT_MAX 32  // mesh hits read per collider

// Dive Collection's landing (UpdatePlayerInAir, at the lift marker): the aim spots near the
// player's ground contact point (within 300, 500 under a coin, and within 150 up or down) and the colliders gathered
// around it (the attached ones whose mesh reaches the point within that height, or that are near
// enough themselves) are sent an event of ATTACK_KIND_DIVE_LANDING pushing away from the point.
void SendDiveLandingEvents(Player* self)
{
    f32 band[2];
    ListFrame frame;
    s32 count;
    Collider** list;
    AimSpot* spot;
    s32 i;

    if (!IsObjectAttached(self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION])) {
        return;
    }
    RecordCameraTimestamp(g_camera);
    PushBackMemoryMark();
    // Mark the colliders near Sly, so that aim spots on them are left to the collider pass.
    GatherCollidersInSphere(self->world, self, g_diveLandingRadius, &self->worldPos, 0, 0, &count, &list);
    for (i = 0; i < count; i++) {
        list[i]->colliderFlags |= COLLIDER_FLAG_DIVE_GATHERED;
    }
    band[0] = self->groundContactPoint.z + g_diveLandingHeightBand[0];
    band[1] = self->groundContactPoint.z + g_diveLandingHeightBand[1];
    // Aim spots in range (a wider one for coins) within the height band of the landing.
    // Each skip jumps to the step at the loop's end: a for loop with continue, a break out of the
    // ancestor walk tested after it, and nested ifs all give retail's code 8 bytes longer.
    BeginListWalkFromFrame::Of(&frame, &g_aimSpotList.list);
    spot = NextInList<AimSpot>::Of(&frame);
    while (spot != 0) {
        ObjectEvent ev;
        Vec4 pos;
        f32 range = g_diveLandingRadius;
        PlacedObject* ancestor;
        s32 far;
        // Spots under a gathered collider are left to the collider pass; coins reach farther.
        for (ancestor = (PlacedObject*)spot->parent; ancestor != 0; ancestor = (PlacedObject*)ancestor->parent) {
            if ((ancestor->desc->flags & 2) && (((Collider*)ancestor)->colliderFlags & COLLIDER_FLAG_DIVE_GATHERED)) {
                goto next;
            }
            if (IsObjectOfKind(ancestor, PICKUP_CLASS_COIN)) {
                range = g_coinSearchRadius;
            }
        }
        GetObjectWorldPosition(spot, &pos);
        far = range < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->groundContactPoint)),
                                                         Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->groundContactPoint))))) - spot->radius;
        if (far) {
            goto next;
        }
        if (pos.z + spot->radius < band[0] || band[1] < pos.z - spot->radius) {
            goto next;
        }
        ev.Clear();
        ev.source = self;
        ev.target = spot;
        {
            Vu0::Vec away = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(self->groundContactPoint));
            Vu0::Q(ev.pos) = Vu0::Q(pos);
            Vu0::Set(ev.velocity, Vu0::MulX(NormalizedOr(away, Vu0::Vec::Of(g_unitXVector)), Vu0::Vec::ScalarAtCall(g_diveLandingPushSpeed)).q);
            ev.strength = self->mass * g_diveLandingStrengthPerMass;
            ev.attackMask = ATTACK_KIND_DIVE_LANDING;
        }
        DeliverObjectEvent(&ev, 0, 0);
    next:
        spot = NextInList<AimSpot>::Of(&frame);
    }
    // The colliders in range whose sphere, or mesh, reaches the height band.
    for (i = 0; i < count; i++) {
        Collider* collider = list[i];
        ObjectEvent ev;
        if (!IsObjectAttached(collider)) {
            continue;
        }
        if (collider->colliderFlags & COLLIDER_FLAG_SPHERE) {
            s32 outside = g_diveLandingRadius < Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(collider->worldPos), Vu0::Q(self->groundContactPoint))))
                || collider->worldPos.z + collider->sphereRadius < band[0] || band[1] < collider->worldPos.z - collider->sphereRadius;
            if (outside) {
                continue;
            }
        } else if (collider->tree.nodes != 0) {
            MeshPointHit hits[DIVE_HIT_MAX];
            s32 hitCount = CollectMeshHits(&self->groundContactPoint, g_diveLandingRadius, collider->tree.count2, (FaceRef*)collider->tree.nodes, 0, &collider->meshCopy, DIVE_HIT_MAX, (MeshHitEntry*)hits);
            s32 j;
            for (j = 0; j < hitCount; j++) {
                if (IsInsideRange((ValueRange*)band, hits[j].point.z)) {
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
            ev.pos = ((Vec4*)collider->meshCopy.verts)[RandomIntInRange(0, collider->meshCopy.vertCount - 1)];
        } else {
            ev.pos = collider->worldPos;
        }
        {
            Vu0::Vec away = Vu0::Sub(Vu0::Vec::Of(collider->worldPos), Vu0::Vec::Of(self->groundContactPoint));
            Vu0::Set(ev.velocity, Vu0::MulX(NormalizedOr(away, Vu0::Vec::Of(g_unitXVector)), Vu0::Vec::ScalarAtCall(g_diveLandingPushSpeed)).q);
            ev.strength = self->mass;
            ev.strength *= g_diveLandingStrengthPerMass;
            ev.attackMask = ATTACK_KIND_DIVE_LANDING;
        }
        DeliverObjectEvent(&ev, 0, 0);
    }
    for (i = 0; i < count; i++) {
        list[i]->colliderFlags &= ~COLLIDER_FLAG_DIVE_GATHERED;
    }
    PopBackMemoryMark();
    g_activeListFrames = frame.prev;
}

#define STUCK_CHECK_INTERVAL 1.0f  // seconds in the sub-state before, and between, the checks
#define STUCK_MIN_PUSH_Z -0.1f     // the summed push's z above it: the contacts hold Sly up

// The contact's normal turned to point from body's side (contacts store it from end 0).
static inline Vu0::Vec ContactNormalFrom(Player* body, BodyContact* contact)
{
    Vu0::Vec normal = Vu0::Vec::Of(contact->normal);
    if (contact->end[0].body != (Collider*)body) {
        normal = Vu0::MulX(normal, Vu0::Vec::Scalar(-1.0f));
    }
    return normal;
}

// Whether Sly is stuck in the air (no ground for over a second, checked once a second): the
// least-squares push of the contact normals against straight down (the Gram matrix of the normals,
// the dots with down, the bounded solve), summed from down; true when the contacts cancel most of
// the pull down (the sum's z above -0.1). He is then tossed to a safe place.
// Each dot is stored with Vu0::StoreX: the qmfc2 is then a reload, in v0, and reload hands its
// registers out in turn (allocate_reload_reg starts after the last one it gave), so the copy of
// the spilled down vector after the solve takes v1 (docs/toolchain/reloads-and-stores.md,
// "A reload where ours had a pseudo").
s32 ShouldPlayerLaunchAtTarget(Player* self)
{
    Vec4 push;
    ContactRow* row;
    BodyContact* contact;
    s32 contactCount = 0;
    f32 now = g_gameTime;
    if (now - self->subStateStartTime < STUCK_CHECK_INTERVAL) {
        return 0;
    }
    if (now - self->launchCheckTime < STUCK_CHECK_INTERVAL) {
        return 0;
    }
    self->launchCheckTime = now;
    if (self->groundContact != 0) {
        return 0;
    }
    BodyContactTable* contactTable = self->contacts;
    if (contactTable != 0) {
        for (row = contactTable->head; row != 0; row = row->next) {
            for (contact = row->head; contact != 0; contact = contact->next) {
                contactCount++;
            }
        }
    }
    if (contactCount == 0) {
        return 0;
    }
    // The Gram matrix of the contact normals, their dots with down, and the solve for how much of
    // each normal pushes against down.
    PushBackMemoryMark();
    Vu0::Vec down = Vu0::MulX(Vu0::Vec::Of(g_unitZVector), Vu0::Vec::Scalar(-1.0f));
    f32* gram = (f32*)AllocateBackMemory(contactCount * contactCount * sizeof(f32));
    f32* downDots = (f32*)AllocateBackMemory(contactCount * sizeof(f32));
    f32* weights = (f32*)AllocateBackMemory(contactCount * sizeof(f32));
    f32* cursor = gram;
    for (row = self->contacts->head; row != 0; row = row->next) {
        for (contact = row->head; contact != 0; contact = contact->next) {
            Vu0::Vec normal = ContactNormalFrom(self, contact);
            for (ContactRow* otherRow = self->contacts->head; otherRow != 0; otherRow = otherRow->next) {
                for (BodyContact* other = otherRow->head; other != 0; other = other->next) {
                    Vu0::Vec otherNormal = ContactNormalFrom(self, other);
                    Vu0::StoreX(*cursor, Vu0::Dot(normal, otherNormal).q);
                    cursor++;
                }
            }
        }
    }
    cursor = downDots;
    for (row = self->contacts->head; row != 0; row = row->next) {
        for (contact = row->head; contact != 0; contact = contact->next) {
            Vu0::Vec normal = ContactNormalFrom(self, contact);
            Vu0::StoreX(*cursor, Vu0::Dot(normal, down).q);
            cursor++;
        }
    }
    SolveActiveSetSystem(contactCount, (u8*)gram, downDots, weights);
    Vu0::Q(push) = down.q;
    cursor = weights;
    for (row = self->contacts->head; row != 0; row = row->next) {
        for (contact = row->head; contact != 0; contact = contact->next) {
            Vu0::Vec normal = ContactNormalFrom(self, contact);
            Vu0::Q(push) = Vu0::MulAddX(Vu0::Vec::Of(push), normal, Vu0::Vec::Scalar(*cursor++)).q;
        }
    }
    PopBackMemoryMark();
    return STUCK_MIN_PUSH_Z < push.z;
}

// Player::jumpStickPhase: where the jump's stick hold is.
#define JUMP_STICK_WAITING 0     // not yet pushed full
#define JUMP_STICK_HELD_FULL 1
#define JUMP_STICK_RELEASED 2
#define JUMP_STICK_NONE 3        // no hold tracked
#define AIR_LAND_DELAY 0.15f     // a landing this soon after entering the state does not count

// Moves the end of the leap in flight (the self pose source) to the target's new place, raised as
// StartPlayerLeap does, with its velocity and the fall gained by the time it lands.
static inline void RetargetPlayerLeap(Player* player, const Vec4& targetPos, const Vec4& targetVel)
{
    ((OwnerSnapshotAttachment*)player->selfPoseSource)->pos = targetPos;
    ((OwnerSnapshotAttachment*)player->selfPoseSource)->pos.z += LEAP_AIM_RAISE;
    ((OwnerSnapshotAttachment*)player->selfPoseSource)->vec = targetVel;
    ((OwnerSnapshotAttachment*)player->selfPoseSource)->vec.z = player->velocity.z + (((OwnerSnapshotAttachment*)player->selfPoseSource)->time - g_gameClock.time) * player->gravity.z;
}

// The update of PLAYER_STATE_AIR: the facing, the stick's tap-or-hold phases that decide whether
// the air steering keeps its direction, a ledge to grab, being stuck, and each sub-state's landing
// or arrival at its leap target (each frame, after StepPlayerInAir). Each leap state reads the game
// clock through a pointer of its own, formed before the leap record is loaded, as retail's order
// shows; LAUNCHED's test is written with named values so that cross-jumping merges it into
// JUMP_ATTACK's compare.
void UpdatePlayerInAir(Player* self)
{
    Vec4 ledgeOffset;
    Vec4 targetPos;
    Vec4 targetVel;
    s32 end;
    if (self->caneMode == PLAYER_CANE_MODE_NONE) {
        switch (self->subState) {
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
            PlaceOnTargetPoint(self->targetPoint, 0, &self->heading, self->targetPointPlace);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
            PlaceOnTargetCurve(self->targetCurve, 0, &self->heading, self->targetCurvePos);
            break;
        default:
            if (g_airFaceVelocitySpeed < Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(self->velocity), Vu0::Q(self->velocity))))) {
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
    } else if (AimPlayerAtTarget(self) == 0) {
        self->heading = self->stickHeading;
    }
    // Track the stick through the jump: a quick tap, or no full push in time, keeps the
    // steering's direction.
    switch (self->jumpStickPhase) {
    case JUMP_STICK_WAITING:
        if (self->stickLevel == 1.0f) {
            self->jumpStickPhase = JUMP_STICK_HELD_FULL;
            self->stickFullTime = g_gameTime;
        } else if (g_jumpStickFullWindow < g_gameTime - self->jumpStartTime) {
            self->steerKeepsDirection = 1;
        }
        break;
    case JUMP_STICK_HELD_FULL:
        if (self->stickLevel < 1.0f) {
            self->jumpStickPhase = JUMP_STICK_RELEASED;
            self->stickReleaseTime = g_gameClock.time;
            if (g_gameClock.time - self->stickFullTime < g_jumpStickTapDuration) {
                self->steerKeepsDirection = 1;
            }
        }
        break;
    case JUMP_STICK_NONE:
        if (0.0f < self->stickLevel) {
            self->steerKeepsDirection = 1;
        }
        break;
    }
    BodyContact* hit = FindPlayerLedgeContact(self, &end, &ledgeOffset);
    if (hit != 0) {
        ContactEnd* hitEnd = &hit->end[1 - end];
        void* part = hitEnd->part;
        self->ledgeCollider = part;
        TransformPointBetweenFrames(0, (PlacedObject*)part, &hitEnd->point, (Vec4*)self->ledgeLocalPoint);
        self->ledgeKind = hit->kind;
        s32 key;
        if (end == 0) {
            key = hit->featureEnd1;
        } else {
            key = hit->featureEnd0;
        }
        self->ledgeKey = key;
        self->ledgeOffset = ledgeOffset;
        SetPlayerState(self, PLAYER_STATE_LEDGE_HANG, PLAYER_SUBSTATE_NONE);
        return;
    }
    if (ShouldPlayerLaunchAtTarget(self) != 0) {
        TossPlayerAtTarget(self, 0, 0.0f);
        return;
    }
    // Land, or follow the moving leap target: each leap updates the arc's end from where the
    // target will be when Sly arrives, then enters the move it leaps to.
    switch (self->subState) {
    // Jump start: fall, or rise once the jump's first moment is over.
    case PLAYER_SUBSTATE_JUMP:
        if (self->velocity.z < 0.0f) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        } else if (g_jumpSubStateDuration < g_gameTime - self->subStateStartTime) {
            if (!(D_00262D18 & PAD_BUTTON_CROSS) && self->jumpStickPhase != JUMP_STICK_NONE) {
                self->steerKeepsDirection = 1;
            }
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_JUMP_RISE);
        }
        break;
    case PLAYER_SUBSTATE_JUMP_RISE:
    case PLAYER_SUBSTATE_BARREL_EXIT:
        if (self->groundContact != 0 && AIR_LAND_DELAY < g_gameTime - self->stateStartTime) {
            SetPlayerState(self, ChoosePlayerNextState(self), -1);
        } else if (self->velocity.z < 0.0f) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        }
        break;
    case PLAYER_SUBSTATE_LAUNCHED:
        if (self->groundContact != 0) {
            f32 delay = AIR_LAND_DELAY;
            f32 startTime = self->stateStartTime;
            if (delay < g_gameTime - startTime) {
                SetPlayerState(self, ChoosePlayerNextState(self), -1);
            }
        }
        break;
    case PLAYER_SUBSTATE_FALL:
        if (self->groundContact != 0) {
            SetPlayerState(self, ChoosePlayerNextState(self), -1);
        }
        break;
    // Leap into a barrel.
    case PLAYER_SUBSTATE_LEAP_INTO_BARREL: {
        const GameClock* clock = &g_gameClock;
        OwnerSnapshotAttachment* rec = (OwnerSnapshotAttachment*)self->selfPoseSource;
        if (rec->time < clock->time) {
            self->contextMode = PLAYER_CONTEXT_MODE_BARREL;
            SetPlayerState(self, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        ComputeObjectFrameAtTime(self->heldObject, 0, rec->time - g_gameClock.time, &targetPos, 0, &targetVel, 0);
        RetargetPlayerLeap(self, targetPos, targetVel);
        break;
    }
    case PLAYER_SUBSTATE_JUMP_ATTACK:
        if (self->groundContact != 0 && g_jumpAttackLandDelay < g_gameTime - self->subStateStartTime) {
            SetPlayerState(self, ChoosePlayerNextState(self), -1);
        }
        break;
    // Dive collection: on landing, the shock wave, then skip the clip to its landing marker.
    case PLAYER_SUBSTATE_DIVE_COLLECTION:
        if (self->groundContact != 0 && g_diveLandingDelay < g_gameTime - self->subStateStartTime) {
            f32 markerTime = GetAnimationMarkerTime((Animation*)self->markerAnim, DIVE_MARKER_LIFT);
            if (((AnimationPlayer*)self->stateAnimPlayer)->time < markerTime) {
                SendDiveLandingEvents(self);
                SeekAnimationPlayer((AnimationPlayer*)self->stateAnimPlayer, 0, markerTime, ((AnimationPlayer*)self->stateAnimPlayer)->speed);
            }
        }
        break;
    // Leap to a point object.
    case PLAYER_SUBSTATE_LEAP_TO_TARGET: {
        const GameClock* clock = &g_gameClock;
        OwnerSnapshotAttachment* rec = (OwnerSnapshotAttachment*)self->selfPoseSource;
        if (rec->time < clock->time) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            break;
        }
        targetPos = *(Vec4*)&self->leapTarget->pos;
        targetVel = g_zeroVector;
        TransformPointAtTime((PlacedObject*)self->leapTarget->parent, 0, rec->time - g_gameClock.time, &targetPos, 0, &targetVel, 0);
        RetargetPlayerLeap(self, targetPos, targetVel);
        break;
    }
    // Leap to a spire.
    case PLAYER_SUBSTATE_LEAP_TO_SPIRE: {
        const GameClock* clock = &g_gameClock;
        OwnerSnapshotAttachment* rec = (OwnerSnapshotAttachment*)self->selfPoseSource;
        if (rec->time < clock->time) {
            self->contextMode = PLAYER_CONTEXT_MODE_SPIRE;
            SetPlayerState(self, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        targetPos = *(Vec4*)&self->targetNode->pos;
        targetVel = g_zeroVector;
        TransformPointAtTime((PlacedObject*)self->targetNode->parent, 0, rec->time - g_gameClock.time, &targetPos, 0, &targetVel, 0);
        RetargetPlayerLeap(self, targetPos, targetVel);
        break;
    }
    // Leap to a rail.
    case PLAYER_SUBSTATE_LEAP_TO_RAIL: {
        const GameClock* clock = &g_gameClock;
        OwnerSnapshotAttachment* rec = (OwnerSnapshotAttachment*)self->selfPoseSource;
        if (rec->time < clock->time) {
            self->contextMode = PLAYER_CONTEXT_MODE_RAIL;
            SetPlayerState(self, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        PathCurve* curve = self->targetTrack->curve;
        if (curve->vt->sampleAtTime != 0) {
            curve->vt->sampleAtTime(curve, self->trackPos, &targetPos, 0);
        }
        TransformPointAtTime((PlacedObject*)self->targetTrack->parent, 0, ((OwnerSnapshotAttachment*)self->selfPoseSource)->time - g_gameClock.time, &targetPos, 0, 0, 0);
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos = targetPos;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos.z += LEAP_AIM_RAISE;
        break;
    }
    // Leap to a sneak point.
    case PLAYER_SUBSTATE_LEAP_TO_POINT: {
        const GameClock* clock = &g_gameClock;
        OwnerSnapshotAttachment* rec = (OwnerSnapshotAttachment*)self->selfPoseSource;
        if (rec->time < clock->time) {
            self->contextMode = self->targetPoint->sneakMode;
            SetPlayerState(self, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        PlaceOnTargetPoint(self->targetPoint, &targetPos, 0, self->targetPointPlace);
        TransformPointBetweenFrames(0, (PlacedObject*)self->targetPoint->parent, &targetPos, &targetPos);
        targetVel = g_zeroVector;
        TransformPointAtTime((PlacedObject*)self->targetPoint->parent, 0, ((OwnerSnapshotAttachment*)self->selfPoseSource)->time - g_gameClock.time, &targetPos, 0, &targetVel, 0);
        RetargetPlayerLeap(self, targetPos, targetVel);
        break;
    }
    // Leap to a sneak curve.
    case PLAYER_SUBSTATE_LEAP_TO_CURVE: {
        const GameClock* clock = &g_gameClock;
        OwnerSnapshotAttachment* rec = (OwnerSnapshotAttachment*)self->selfPoseSource;
        if (rec->time < clock->time) {
            self->contextMode = self->targetCurve->sneakMode;
            SetPlayerState(self, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        PlaceOnTargetCurve(self->targetCurve, &targetPos, 0, self->targetCurvePos);
        TransformPointBetweenFrames(0, (PlacedObject*)self->targetCurve->parent, &targetPos, &targetPos);
        targetVel = g_zeroVector;
        TransformPointAtTime((PlacedObject*)self->targetCurve->parent, 0, ((OwnerSnapshotAttachment*)self->selfPoseSource)->time - g_gameClock.time, &targetPos, 0, &targetVel, 0);
        RetargetPlayerLeap(self, targetPos, targetVel);
        break;
    }
    // Leap to a hook.
    case PLAYER_SUBSTATE_LEAP_TO_HOOK: {
        OwnerSnapshotAttachment* rec = (OwnerSnapshotAttachment*)self->selfPoseSource;
        if (rec->time < g_gameTime) {
            SetPlayerState(self, PLAYER_STATE_SWING, PLAYER_SUBSTATE_SWING);
        } else {
            ScorePlayerLeapToPoint(self, self->boundObject->parent, rec->time - g_gameTime, &self->boundObject->pos, 0, &rec->pos, &rec->vec);
        }
        break;
    }
    // Leap to a climbing path.
    case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
        if (((OwnerSnapshotAttachment*)self->selfPoseSource)->time < g_gameTime) {
            SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_GRAB);
        }
        break;
    case PLAYER_SUBSTATE_DOUBLE_JUMP:
        if (self->groundContact != 0) {
            SetPlayerState(self, ChoosePlayerNextState(self), -1);
        }
        break;
    }
    // A leap whose arc now needs too great a change of velocity is abandoned for a fall.
    if (self->subState <= PLAYER_SUBSTATE_LEAP_TO_CLIMB) {
        if (self->subState >= PLAYER_SUBSTATE_LEAP_TO_TARGET) {
            f32 remaining = ((OwnerSnapshotAttachment*)self->selfPoseSource)->time - g_gameClock.time + g_gameClock.dt;
            EvaluateHermiteVectorSegment(remaining, 0.0f, 1.0f, &self->pos, &self->velocity, &((OwnerSnapshotAttachment*)self->selfPoseSource)->pos, &((OwnerSnapshotAttachment*)self->selfPoseSource)->vec, 0, 0, &targetPos);
            EvaluateHermiteVectorSegment(remaining, remaining, 1.0f, &self->pos, &self->velocity, &((OwnerSnapshotAttachment*)self->selfPoseSource)->pos, &((OwnerSnapshotAttachment*)self->selfPoseSource)->vec, 0, 0, &targetVel);
            if (g_leapMaxVelocityChange[0] < (Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(targetPos))) + Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(targetVel)))) * (remaining * 0.5f)) {
                SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            }
        }
    }
}

// Solves for the time at which a ballistic path (from start with velocity, less targetVel's z,
// under the player's gravity) reaches the height of target. Gives 1 and the larger root when it is
// positive, else 0.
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
        roots[0] = (roots[1] >? roots[0]);
        break;
    }
    if (roots[0] <= 0.0f) {
        return 0;
    }
    *time = roots[0];
    return 1;
}

// The larger of two floats.
static inline f32 MaxF(f32 first, f32 second) { return first >? second; }

// The jump's launch velocity: the current one with an upward speed by the jump kind (fixed
// speeds scaled by gravity, or the speed that reaches the apex height above the ground), never
// below the current one. The state test with two equal arms is retail's: its dead `li v1,3` and
// `lw v0,0x2220` are what reorg leaves of a compare with 3 once the arms' repeated stores are
// deleted, and its join is why velocity->z is read again from memory for the max
// (docs/TOOLCHAIN.md, CSE).
void ComputePlayerJumpVelocity(Player* self, Vec4* velocity)
{
    f32 speedZ;
    switch (self->jumpKind) {
    case PLAYER_JUMP_KIND_FROM_HOLD:
        speedZ = g_jumpKind1SpeedBase * Fpu::Sqrt(self->gravityScale);
        break;
    case PLAYER_JUMP_KIND_FROM_LEDGE:
        speedZ = g_jumpKind4SpeedBase * Fpu::Sqrt(self->gravityScale);
        break;
    case PLAYER_JUMP_KIND_3:
        speedZ = g_jumpKind3SpeedBase * Fpu::Sqrt(self->gravityScale);
        break;
    case PLAYER_JUMP_KIND_STANDING:
    case PLAYER_JUMP_KIND_RUNNING: {
        // v = sqrt(2 g h): the speed that rises to the apex height above the ground (gravity.z
        // is negative, as is the height from the apex down to Sly).
        f32 belowApex = self->worldPos.z - (self->groundContactPoint.z + g_jumpApexHeight);
        speedZ = Fpu::Sqrt(MaxF(0.0f, (belowApex + belowApex) * self->gravity.z));
        break;
    }
    }
    *velocity = self->velocity;
    velocity->z = speedZ;
    if (self->state == PLAYER_STATE_SWING) {
        velocity->z = speedZ;
    } else {
        velocity->z = speedZ;
    }
    velocity->z = velocity->z >? self->velocity.z;
}

// A quadratic of input, held within the range.
static inline f32 EvalClampedQuadratic(const f32* poly, const f32* range, f32 input)
{
    f32 value = poly[0] + input * (poly[1] + input * poly[2]);
    f32 lo = range[0];
    f32 hi = range[1];
    if (value < lo) {
        value = lo;
    } else if (hi < value) {
        value = hi;
    }
    return value;
}

// Gives the object's velocity with its upward speed boosted: z replaced by a clamped quadratic of it
// (g_upwardBoostCurve within g_upwardBoostRange), but never below the original z.
void ComputeUpwardBoostVelocity(PlacedObject* self, Vec4* velocity)
{
    *velocity = self->velocity;
    f32 boosted = EvalClampedQuadratic(g_upwardBoostCurve, g_upwardBoostRange, velocity->z);
    velocity->z = boosted;
    velocity->z = (boosted >? self->velocity.z);
}

// The same boost with a curve of slope 1 (g_upwardBoostUnitSlopeCurve).
void ComputeUpwardBoostVelocityUnitSlope(PlacedObject* self, Vec4* velocity)
{
    *velocity = self->velocity;
    f32 boosted = EvalClampedQuadratic(g_upwardBoostUnitSlopeCurve, g_upwardBoostUnitSlopeRange, velocity->z);
    velocity->z = boosted;
    velocity->z = (boosted >? self->velocity.z);
}

// Sets the link offset of the global point object list (TargetFindingPoint::link).
void SetPointObjectListLinkOffset(void)
{
    SetListLinkOffset(&g_pointObjects, 0x50);  // TargetFindingPoint::link (the toolchain headers have no offsetof)
}

// Empties the global point object list.
void ClearPointObjectList(void)
{
    ClearList(&g_pointObjects);
}

// Registers the object and adds it to the global list of point objects.
void RegisterPointObject(TargetFindingPoint* self)
{
    RegisterObject(self);
    AppendToList(&g_pointObjects, self);
}

// Unregisters the object and removes it from the global list of point objects.
void UnregisterPointObject(TargetFindingPoint* self)
{
    UnregisterObject(self);
    RemoveFromList(&g_pointObjects, self);
}
