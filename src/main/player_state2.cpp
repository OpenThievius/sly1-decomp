// SPDX-License-Identifier: CC0-1.0
// From 0x17D248 to 0x17FE00: the player's mode 2 (StepPlayerInAir, ControlPlayerInAir,
// UpdatePlayerInAir) with its ledge contacts and jump velocities, then the point objects' list.
// Its name is ours, after the player's mode 2, which holds nearly all of its code.
#include "common.h"
#include "game_clock.h"
#include "attack_kind.h"
#include "pickup.h"
#include "player_state.h"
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
extern u16 D_00262D18;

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

// The step of PLAYER_STATE_AIR: turns toward the heading matrix, then by sub-state: 6 steers toward the
// stick's target position, 8 holds the player up against gravity until a marker of its animation
// and then steers to rest, 4 and 9 to 15 do nothing more, and the others push toward the stick's
// wanted ground velocity with a lift when falling too slowly.
void StepPlayerInAir(Player* self)
{
    Vec4 work;
    Vec4 wanted;
    TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnGain);
    switch (self->subState) {
    // Launched: steer toward the stick's push added to the launch direction.
    case PLAYER_SUBSTATE_LAUNCHED:
        if (0.0001f < self->stickLevel) {
            ComputePolarOffset((Vec3*)&work, self->stickHeading, self->stickLevel * self->jumpSpeed, 0.0f);
            Vu0::Q(wanted) = Vu0::Add(Vu0::Q(self->steerDirection), Vu0::Q(work));
            wanted.z = self->velocity.z;
            SteerColliderTowardPosition(self, 0, 0, &wanted, g_launchedVelocityGain, g_gameClock.dt);
        }
        break;
    // Dive collection: float against gravity until the lift marker, stop until the rest marker.
    case PLAYER_SUBSTATE_DIVE_COLLECTION: {
        f32 restUntil = GetAnimationMarkerTime((Animation*)self->markerAnim, 0x1BA);
        f32 liftUntil = GetAnimationMarkerTime((Animation*)self->markerAnim, 0x1BB);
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
    case 9:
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
        const u128& fb = Vu0::Q(g_unitXVector);
        Vu0::Vec horizontal = Vu0::Vec::Of(work);
        Vu0::Vec lengthVec = Vu0::Length(horizontal);
        if (Vu0::ToFloat(lengthVec) < 0.0001f) {
            Vu0::Set(work, fb);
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
            f32 speed = self->gravityScale;
            if (self->velocity.z < g_airFallSpeedLimit * Fpu::Sqrt(speed)) {
                force.z = (g_airFallSpeedLimit * Fpu::Sqrt(speed) - self->velocity.z) * g_airFallLimitGain;
            }
        }
        Vu0::Q(worldForce) = Vu0::Rotate(basis, Vu0::Q(force));
        AddColliderForce(self, &worldForce);
        break;
    }
    }
}

// Records the leap in the self pose source: when it lands, the aim point (raised 75) and the
// velocity on landing.
static inline void StartPlayerLeap(Player* player, f32 flightTime, const Vec4& aim, const Vec4& land)
{
    ((OwnerSnapshotAttachment*)player->selfPoseSource)->time = g_gameTime + flightTime;
    ((OwnerSnapshotAttachment*)player->selfPoseSource)->pos = aim;
    ((OwnerSnapshotAttachment*)player->selfPoseSource)->pos.z += 75.0f;
    ((OwnerSnapshotAttachment*)player->selfPoseSource)->vec = land;
    ((OwnerSnapshotAttachment*)player->selfPoseSource)->vec.z = player->velocity.z + flightTime * player->gravity.z;
}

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
// parts and point objects within 600 units and leaps at it (sub-state 4 for a part, 9 for a point).
void ControlPlayerInAir(Player* self, PadRecord* pad)
{
    Vec4 aim;
    // Steer from the stick, except during the leaps and the attack moves; a push against the
    // current motion keeps the ground speed instead of braking.
    switch (self->subState) {
    case 4:
    case 6:
    case 9:
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
        break;
    default:
        ComputePolarOffset((Vec3*)&aim, self->stickHeading, self->stickLevel * self->jumpSpeed, 0.0f);
        Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::RotateTransposed(self->headingMatrix, Vu0::Q(aim)), Vu0::Scalar(-1.0f));
        if ((self->subState != 0 || self->jumpStickPhase == 3) && self->steerKeepsDirection == 0) {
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
    case 3:
        if (!(g_doubleJumpLeapDelay[0] < g_gameTime - self->subStateStartTime)) {
            return;
        }
    case 1:
    case 2:
    case 5:
    default: {
        Vec4 bestAim;
        Vec4 land;
        Vec4 bestLand;
        ListFrame frame;                // the list walks' frame: retail leaves its 16 bytes at 0x50 untouched
        ListedCollisionPart* best = 0;
        TargetFindingPoint* bestPoint = 0;
        f32 bestCost = 1500.0f;
        f32 bestT;
        f32 time;
        f32 cost;
        for (ListedCollisionPart* part = (ListedCollisionPart*)g_partList.head; part != 0; part = *(ListedCollisionPart**)&part->listLink) {
            if (360000.0f < GroundDistanceSquared(part->worldPos, self->worldPos)) {
                continue;
            }
            if (part->worldPos.z + part->maxHeightAbove < self->worldPos.z) {
                continue;
            }
            ScorePlayerTargetPlacement(self, &self->velocity, part, &part->worldPos, 0, &time, &cost, &aim, &land);
            if (bestCost < cost) {
                continue;
            }
            Vec4 rel;
            Vec4 dv;
            Vec4 end;
            f32 segmentParam;
            f32 distance;
            Vu0::Q(rel) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(part->pos));
            Vu0::Q(dv) = Vu0::Sub(Vu0::Q(self->velocity), Vu0::Q(part->velocity));
            Vu0::Q(end) = Vu0::MulAddX(Vu0::Q(rel), Vu0::Q(dv), Vu0::Scalar(MinF(0.25f, time)));
            rel.z = end.z = 0.0f;
            MeasurePointToSegment((Vec4*)&g_zeroVector, &rel, &end, &segmentParam, &distance);
            if ((100.0f < distance || segmentParam == 0.0f) && (25.0f < distance || 0.0f < self->velocity.z)) {
                continue;
            }
            best = part;
            bestPoint = 0;
            bestAim = aim;
            bestLand = land;
            bestT = time;
            bestCost = cost;
        }
        for (TargetFindingPoint* point = (TargetFindingPoint*)g_pointObjects.head; point != 0; point = *(TargetFindingPoint**)&point->link) {
            Vec4 pos;
            Vec4 vel;
            Vec4 rel;
            Vec4 dv;
            Vec4 dir;                      // a local the original declared and never used: retail leaves its 16-byte slot at 0xA0 untouched
            Vec4 end;
            f32 segmentParam;
            f32 distance;
            ConvertPositionToWorld(point, &pos);
            if (360000.0f < GroundDistanceSquared(pos, self->worldPos)) {
                continue;
            }
            ScorePlayerTargetPlacement(self, (Vec4*)&self->velocity, point->parent, &pos, 0, &time, &cost, &aim, &land);
            if (bestCost < cost) {
                continue;
            }
            ComputeObjectMotionInFrame((PlacedObject*)point->parent, 0, &pos, &vel, 0, 0, 0);
            Vu0::Q(rel) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(pos));
            Vu0::Q(dv) = Vu0::Sub(Vu0::Q(self->velocity), Vu0::Q(vel));
            Vu0::Q(end) = Vu0::MulAddX(Vu0::Q(rel), Vu0::Q(dv), Vu0::Scalar(MinF(0.25f, time)));
            rel.z = end.z = 0.0f;
            MeasurePointToSegment((Vec4*)&g_zeroVector, &rel, &end, &segmentParam, &distance);
            if ((distance > point->radius || segmentParam == 0.0f) && (point->radius * 0.25f < distance || 0.0f < self->velocity.z)) {
                continue;
            }
            bestPoint = point;
            best = 0;
            bestAim = aim;
            bestLand = land;
            bestT = time;
            bestCost = cost;
        }
        if (best != 0) {
            if (self->state != 2 || self->subState != 5) {
                void* held = self->heldObject;
                if (held != best) {
                    InitContactPairFlags(self->world, best);
                    if (held != 0) {
                        InitContactPairFlags(self->world, (Collider*)held);
                    }
                }
                StartPlayerLeap(self, bestT, bestAim, bestLand);
                self->heldObject = best;
                SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_LEAP_INTO_BARREL);
                return;
            }
        }
        if (bestPoint != 0) {
            StartPlayerLeap(self, bestT, bestAim, bestLand);
            self->leapTarget = bestPoint;
            SetPlayerState(self, PLAYER_STATE_AIR, 9);
        }
        return;
    }
    case 0:
    case 4:
    case 7:
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
        return;
    }
}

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
    if (0.7f < faceA->normal.z && faceB->normal.z < 0.55f) {
        flat = faceB;
    } else if (faceA->normal.z < 0.55f && 0.7f < faceB->normal.z) {
        flat = faceA;
    } else {
        return 0;
    }
    Vec4* verts = (Vec4*)mesh->verts;
    Vec4 edgeDir;
    Vec4 normal;
    u128 vb = Vu0::Q(verts[edge->vertB]);
    u128 va = Vu0::Q(verts[edge->vertA]);
    Vu0::Q(edgeDir) = Vu0::Sub(vb, va);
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

// Probes the surroundings of a ledge point: builds a frame at point from the direction in src and
// tests eleven fixed segments of it (g_probeSegmentEndpoints) against the contacted objects' parts.
// Gives 1 when at least two segments meet a surface with a normal over 0.7 and none of the first
// two (or one starting inside) meets anything; otherwise 0.
s32 TestProbeSegmentsAgainstColliders(Collider* self, void* point, Quad16* src)
{
    u8 scratch[0x100] __attribute__((aligned(16)));
    Quad16& direction = *(Quad16*)scratch;
    direction = *src;
    s32 hits = 0;
    // stack scratch: a frame and the segment spans, not an object
    BuildPerpendicularPair((Vec4*)&direction, (Vec4*)(scratch + 0x10), &g_unitZVector, &g_unitZVector);
    BuildMatrixFromRotationAndTranslation((const Vec4*)point, (const Mat3*)&direction, (Mat4A*)(scratch + 0x30));
    for (s32 i = 0; (u32)i < 0x16; i += 2) {
        TransformByMatrixWithW((const Quad16*)(scratch + 0x30), &g_probeSegmentEndpoints[i], 1.0f, (Vec4*)(scratch + 0x70));
        TransformByMatrixWithW((const Quad16*)(scratch + 0x30), &g_probeSegmentEndpoints[i + 1], 1.0f, (Vec4*)(scratch + 0x80));
        ContactRow03* row = self->contacts->head;
        while (row) {
            Collider* other = row->other;
            if (!(other->colliderFlags & 0x40000000000ULL)) {
                Collider* part = (Collider*)other->parts.head;
                while (part) {
                    if (!(part->colliderFlags & 0x80000000000ULL)) {
                        // stack scratch: the span buffer, not an object
                        if (CollectColliderSpans(part, (Vec4*)(scratch + 0x70), (Vec4*)(scratch + 0x80), 1, (ColliderSpan*)(scratch + 0x90)) > 0) {
                            if (i < 4) return 0;
                            if (*(f32*)(scratch + 0xD0) == 0.0f) return 0;
                            if (0.7f < *(f32*)(scratch + 0xB8)) hits++;
                        }
                    }
                    part = (Collider*)part->partLink.next;
                }
            }
            row = row->next;
        }
    }
    return hits >= 2;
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

// Works out in *offset the horizontal direction away from a ledge for a contact on part, by the
// contact's kind: 1 (a vertex) sums the ledge edges on that vertex, 3 (an edge) takes that edge's,
// 2 (a face group) sums its edges the tree reaches. Then it tests the probe segments at the point
// (TestProbeSegmentsAgainstColliders) and gives 1 when the ledge is usable.
s32 ComputeLedgeOffsetForContact(Collider* self, Collider* part, Vec4* point, s32 kind, void* feature, Vec4* offset)
{
    u8 scratch[0x100] __attribute__((aligned(16)));
    Vec4 gap;
    switch (kind) {
    case 1: {
        CollisionMesh* mesh = &part->meshCopy;
        u128 acc = Vu0::Q(g_zeroVector);
        s32 found = 0;
        s32 n = CollectEntriesForKey((KeyedPointSet*)mesh, (KeyedPointSet*)&part->tree, (Vec4*)feature - (Vec4*)mesh->verts, 0x40, (KeyedEdge**)scratch);
        for (s32 i = 0; i < n; i++) {
            if (ComputeLedgeEdgeOffset(self, part, ((MeshEdgePair**)scratch)[i], &gap) != 0) {
                found = 1;
                acc = Vu0::Add(acc, Vu0::Q(gap));
            }
        }
        if (found == 0) {
            return 0;
        }
        Vu0::Q(*offset) = Vu0::NormalizeOr(acc, Vu0::Q(g_unitXVector));
        break;
    }
    case 3:
        if (ComputeLedgeEdgeOffset(self, part, (MeshEdgePair*)feature, offset) == 0) {
            return 0;
        }
        break;
    case 2: {
        EdgeGroup* group = (EdgeGroup*)feature;
        if (group->normalZ < 0.7f) {
            return 0;
        }
        u128 sum = Vu0::Q(g_zeroVector);
        s32 found = 0;
        Vec4* verts;
        for (EdgeNode* edge = group->firstEdges; edge != 0; edge = edge->nextInFirst) {
            if (ComputeLedgeEdgeOffset(self, part, edge, (Vec4*)scratch) != 0) {
                verts = (Vec4*)part->meshCopy.verts;
                // stack scratch: the span buffer, not an object
                if (CollectTreeNodeSpans(self->tree.nodes, verts + edge->vertA, verts + edge->vertB, 0, 2, (ColliderSpan*)(scratch + 0x10)) > 0) {
                    found = 1;
                    sum = Vu0::Add(sum, Vu0::Q(*(Vec4*)scratch));
                }
            }
        }
        for (EdgeNode* edge = group->secondEdges; edge != 0; edge = edge->nextInSecond) {
            if (ComputeLedgeEdgeOffset(self, part, edge, (Vec4*)scratch) != 0) {
                verts = (Vec4*)part->meshCopy.verts;
                // stack scratch: the span buffer, not an object
                if (CollectTreeNodeSpans(self->tree.nodes, verts + edge->vertA, verts + edge->vertB, 0, 2, (ColliderSpan*)(scratch + 0x10)) > 0) {
                    found = 1;
                    sum = Vu0::Add(sum, Vu0::Q(*(Vec4*)scratch));
                }
            }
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

// Looks for a contact the player could grab as a ledge (not in the first 0.15 s of the state): of
// its vertex, edge and face contacts it keeps the highest one with a usable ledge
// (ComputeLedgeOffsetForContact) that the player is not moving away from and whose point is not
// just inside the other tree. Gives it with the side in *outEnd and the offset in *outPos, or null.
BodyContact* FindPlayerLedgeContact(Player* self, s32* outEnd, Vec4* outPos)
{
    Vec4 offset;
    Vec4 clearPoint;
    BodyContact* contact;
    if (g_gameTime - self->stateStartTime < 0.15f) {
        return 0;
    }
    BodyContact* best = 0;
    for (ContactRow03* row = self->contacts->head; row != 0; row = row->next) {
        for (contact = row->head; contact != 0; contact = contact->next) {
            s32 side = (Collider*)self != contact->end[0].body;
            Collider* other = contact->end[1 - side].part;
            Collider* owner = other;
            // Skip contacts with objects whose owner carries the 0x8000 << 22 mark of its
            // ledge flags [inference: no hanging from it].
            while (owner != 0 && (owner->colliderFlags & (0xF000ULL << 24)) == 0) {
                owner = (Collider*)owner->parent;
            }
            if (owner != 0 && (owner->colliderFlags & (0xF000ULL << 24)) == (0x8000ULL << 22)) {
                continue;
            }
            s32 extra;
            // The contact's ledge feature (vertex, edge or face) on the other side.
            switch (contact->kind) {
            case 1:
                if (side == 0) {
                    continue;
                }
                extra = contact->featureEnd0;
                break;
            case 3:
                if (side == 0) {
                    extra = contact->featureEnd1;
                } else {
                    extra = contact->featureEnd0;
                }
                break;
            case 2:
                if (side == 1) {
                    continue;
                }
                extra = contact->featureEnd1;
                break;
            default:
                continue;
            }
            if (ComputeLedgeOffsetForContact(self, other, &contact->end[1 - side].point, contact->kind, (void*)extra, &offset) == 0) {
                continue;
            }
            if ((self->stateBits & 2) == 0 || (contact->end[1 - side].body->stateBits & 2) == 0) {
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

// Gives state 0 normally; with the stick pushed, 1 when the six-way blend is set and 5 when only
// the eight-way blend is.
s32 ChoosePlayerNextState(Player* self)
{
    s32 next;
    if (0.0f < self->stickLevel) {
        if (self->sixWayBlend != 0) {
            next = 1;
        } else {
            next = self->eightWayBlend ? 5 : 0;
        }
    } else next = 0;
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

// Dive Collection's landing: the class 0x75 objects near the player's ground contact point at 0x6A0
// (within 300, 500 under a class 0x58 parent, and within 150 up or down) and the colliders gathered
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
        list[i]->colliderFlags |= (u64)0x8000 << 47;
    }
    band[0] = self->groundContactPoint.z + g_diveLandingHeightBand[0];
    band[1] = self->groundContactPoint.z + g_diveLandingHeightBand[1];
    // Aim spots in range (a wider one for coins) within the height band of the landing.
    BeginListWalkFromFrame::Of(&frame, &g_aimSpotList.list);
    spot = NextInList<AimSpot>::Of(&frame);
    while (spot != 0) {
        ObjectEvent ev;
        Vec4 pos;
        f32 range = g_diveLandingRadius;
        PlacedObject* ancestor;
        s32 far;
        for (ancestor = (PlacedObject*)spot->parent; ancestor != 0; ancestor = (PlacedObject*)ancestor->parent) {
            if ((ancestor->desc->flags & 2) && (((Collider*)ancestor)->colliderFlags & ((u64)0x8000 << 47))) {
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
        if (collider->colliderFlags & ((u64)0x8000 << 25)) {
            s32 outside = g_diveLandingRadius < Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(collider->worldPos), Vu0::Q(self->groundContactPoint))))
                || collider->worldPos.z + collider->sphereRadius < band[0] || band[1] < collider->worldPos.z - collider->sphereRadius;
            if (outside) {
                continue;
            }
        } else if (collider->tree.nodes != 0) {
            MeshPointHit hits[32];
            s32 hitCount = CollectMeshHits(&self->groundContactPoint, g_diveLandingRadius, collider->tree.count2, (FaceRef*)collider->tree.nodes, 0, &collider->meshCopy, 32, (MeshHitEntry*)hits);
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
        list[i]->colliderFlags &= ~((u64)0x8000 << 47);
    }
    PopBackMemoryMark();
    g_activeListFrames = frame.prev;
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
    Vec4 acc;
    ContactRow03* row;
    BodyContact* contact;
    s32 n = 0;
    f32 now = g_gameTime;
    if (now - self->subStateStartTime < 1.0f) {
        return 0;
    }
    if (now - self->launchCheckTime < 1.0f) {
        return 0;
    }
    self->launchCheckTime = now;
    if (self->groundContact != 0) {
        return 0;
    }
    BodyContactTable* ct = self->contacts;
    if (ct != 0) {
        for (row = ct->head; row != 0; row = row->next) {
            for (contact = row->head; contact != 0; contact = contact->next) {
                n++;
            }
        }
    }
    if (n == 0) {
        return 0;
    }
    PushBackMemoryMark();
    Vu0::Vec down = Vu0::MulX(Vu0::Vec::Of(g_unitZVector), Vu0::Vec::Scalar(-1.0f));
    f32* gram = (f32*)AllocateBackMemory(n * n * 4);
    f32* rhs = (f32*)AllocateBackMemory(n * 4);
    f32* sol = (f32*)AllocateBackMemory(n * 4);
    f32* cursor = gram;
    for (row = self->contacts->head; row != 0; row = row->next) {
        for (contact = row->head; contact != 0; contact = contact->next) {
            Vu0::Vec na = Vu0::Vec::Of(contact->normal);
            if (contact->end[0].body != (Collider*)self) {
                na = Vu0::MulX(na, Vu0::Vec::Scalar(-1.0f));
            }
            for (ContactRow03* rb = self->contacts->head; rb != 0; rb = rb->next) {
                for (BodyContact* other = rb->head; other != 0; other = other->next) {
                    Vu0::Vec nb = Vu0::Vec::Of(other->normal);
                    if (other->end[0].body != (Collider*)self) {
                        nb = Vu0::MulX(nb, Vu0::Vec::Scalar(-1.0f));
                    }
                    Vu0::StoreX(*cursor, Vu0::Dot(na, nb).q);
                    cursor++;
                }
            }
        }
    }
    cursor = rhs;
    for (row = self->contacts->head; row != 0; row = row->next) {
        for (contact = row->head; contact != 0; contact = contact->next) {
            Vu0::Vec na = Vu0::Vec::Of(contact->normal);
            if (contact->end[0].body != (Collider*)self) {
                na = Vu0::MulX(na, Vu0::Vec::Scalar(-1.0f));
            }
            Vu0::StoreX(*cursor, Vu0::Dot(na, down).q);
            cursor++;
        }
    }
    SolveActiveSetSystem(n, (u8*)gram, rhs, sol);
    Vu0::Q(acc) = down.q;
    cursor = sol;
    for (row = self->contacts->head; row != 0; row = row->next) {
        for (contact = row->head; contact != 0; contact = contact->next) {
            Vu0::Vec na = Vu0::Vec::Of(contact->normal);
            if (contact->end[0].body != (Collider*)self) {
                na = Vu0::MulX(na, Vu0::Vec::Scalar(-1.0f));
            }
            Vu0::Q(acc) = Vu0::MulAddX(Vu0::Vec::Of(acc), na, Vu0::Vec::Scalar(*cursor++)).q;
        }
    }
    PopBackMemoryMark();
    return -0.1f < acc.z;
}

// The update of PLAYER_STATE_AIR: the facing, the stick's tap-or-hold phases that decide whether
// the air steering keeps its direction, a ledge to grab, being stuck, and each sub-state's landing
// or arrival at its leap target. Each leap state reads the game clock through a pointer of its
// own, formed before the leap record is loaded, as retail's order shows; state 6's test is
// written with named values so that cross-jumping merges it into state 7's compare.
void UpdatePlayerInAir(Player* self)
{
    Vec4 ledgeOffset;
    Vec4 targetPos;
    Vec4 targetVel;
    s32 end;
    if (self->caneMode == PLAYER_CANE_MODE_NONE) {
        switch (self->subState) {
        case 13:
            PlaceOnTargetPoint(self->targetPoint, 0, &self->heading, self->targetPointPlace);
            break;
        case 12:
            PlaceOnTargetCurve(self->targetCurve, 0, &self->heading, self->targetCurvePos);
            break;
        default:
            if (g_airFaceVelocitySpeed < Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(self->velocity), Vu0::Q(self->velocity))))) {
                self->heading = ArctangentOfRatio(self->velocity.y, self->velocity.x);
            }
            break;
        case 0:
            self->heading = self->stickHeading;
            break;
        case 7:
        case 8:
            break;
        }
    } else if (AimPlayerAtTarget(self) == 0) {
        self->heading = self->stickHeading;
    }
    // Track the stick through the jump: a quick tap, or no full push in time, keeps the
    // steering's direction.
    switch (self->jumpStickPhase) {
    case 0:
        if (self->stickLevel == 1.0f) {
            self->jumpStickPhase = 1;
            self->stickFullTime = g_gameTime;
        } else if (g_jumpStickFullWindow < g_gameTime - self->jumpStartTime) {
            self->steerKeepsDirection = 1;
        }
        break;
    case 1:
        if (self->stickLevel < 1.0f) {
            self->jumpStickPhase = 2;
            self->stickReleaseTime = g_gameClock.time;
            if (g_gameClock.time - self->stickFullTime < g_jumpStickTapDuration) {
                self->steerKeepsDirection = 1;
            }
        }
        break;
    case 3:
        if (0.0f < self->stickLevel) {
            self->steerKeepsDirection = 1;
        }
        break;
    }
    BodyContact* hit = FindPlayerLedgeContact(self, &end, &ledgeOffset);
    if (hit != 0) {
        ContactEnd03* hitEnd = &hit->end[1 - end];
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
    case 0:
        if (self->velocity.z < 0.0f) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        } else if (g_jumpSubStateDuration < g_gameTime - self->subStateStartTime) {
            if (!(D_00262D18 & 0x40) && self->jumpStickPhase != 3) {
                self->steerKeepsDirection = 1;
            }
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_JUMP_RISE);
        }
        break;
    case 1:
    case 5:
        if (self->groundContact != 0 && 0.15f < g_gameTime - self->stateStartTime) {
            SetPlayerState(self, ChoosePlayerNextState(self), -1);
        } else if (self->velocity.z < 0.0f) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        }
        break;
    case 6:
        if (self->groundContact != 0) {
            f32 delay = 0.15f;
            f32 startTime = self->stateStartTime;
            if (delay < g_gameTime - startTime) {
                SetPlayerState(self, ChoosePlayerNextState(self), -1);
            }
        }
        break;
    case 2:
        if (self->groundContact != 0) {
            SetPlayerState(self, ChoosePlayerNextState(self), -1);
        }
        break;
    // Leap into a barrel.
    case 4: {
        const GameClock* clock = &g_gameClock;
        OwnerSnapshotAttachment* rec = (OwnerSnapshotAttachment*)self->selfPoseSource;
        if (rec->time < clock->time) {
            self->contextMode = PLAYER_CONTEXT_MODE_BARREL;
            SetPlayerState(self, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        ComputeObjectFrameAtTime(self->heldObject, 0, rec->time - g_gameClock.time, &targetPos, 0, &targetVel, 0);
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos = targetPos;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos.z += 75.0f;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->vec = targetVel;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->vec.z = self->velocity.z + (((OwnerSnapshotAttachment*)self->selfPoseSource)->time - g_gameClock.time) * self->gravity.z;
        break;
    }
    case 7:
        if (self->groundContact != 0 && g_jumpAttackLandDelay < g_gameTime - self->subStateStartTime) {
            SetPlayerState(self, ChoosePlayerNextState(self), -1);
        }
        break;
    // Dive collection: on landing, the shock wave, then skip the clip to its landing marker.
    case 8:
        if (self->groundContact != 0 && g_diveLandingDelay < g_gameTime - self->subStateStartTime) {
            f32 markerTime = GetAnimationMarkerTime((Animation*)self->markerAnim, 0x1BB);
            if (((AnimationPlayer*)self->stateAnimPlayer)->time < markerTime) {
                SendDiveLandingEvents(self);
                SeekAnimationPlayer((AnimationPlayer*)self->stateAnimPlayer, 0, markerTime, ((AnimationPlayer*)self->stateAnimPlayer)->speed);
            }
        }
        break;
    // Leap to a point object.
    case 9: {
        const GameClock* clock = &g_gameClock;
        OwnerSnapshotAttachment* rec = (OwnerSnapshotAttachment*)self->selfPoseSource;
        if (rec->time < clock->time) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            break;
        }
        targetPos = *(Vec4*)&self->leapTarget->pos;
        targetVel = g_zeroVector;
        TransformPointAtTime((PlacedObject*)self->leapTarget->parent, 0, rec->time - g_gameClock.time, &targetPos, 0, &targetVel, 0);
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos = targetPos;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos.z += 75.0f;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->vec = targetVel;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->vec.z = self->velocity.z + (((OwnerSnapshotAttachment*)self->selfPoseSource)->time - g_gameClock.time) * self->gravity.z;
        break;
    }
    // Leap to a spire.
    case 10: {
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
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos = targetPos;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos.z += 75.0f;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->vec = targetVel;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->vec.z = self->velocity.z + (((OwnerSnapshotAttachment*)self->selfPoseSource)->time - g_gameClock.time) * self->gravity.z;
        break;
    }
    // Leap to a rail.
    case 11: {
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
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos.z += 75.0f;
        break;
    }
    // Leap to a sneak point.
    case 13: {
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
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos = targetPos;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos.z += 75.0f;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->vec = targetVel;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->vec.z = self->velocity.z + (((OwnerSnapshotAttachment*)self->selfPoseSource)->time - g_gameClock.time) * self->gravity.z;
        break;
    }
    // Leap to a sneak curve.
    case 12: {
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
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos = targetPos;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->pos.z += 75.0f;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->vec = targetVel;
        ((OwnerSnapshotAttachment*)self->selfPoseSource)->vec.z = self->velocity.z + (((OwnerSnapshotAttachment*)self->selfPoseSource)->time - g_gameClock.time) * self->gravity.z;
        break;
    }
    // Leap to a hook.
    case 14: {
        OwnerSnapshotAttachment* rec = (OwnerSnapshotAttachment*)self->selfPoseSource;
        if (rec->time < g_gameTime) {
            SetPlayerState(self, PLAYER_STATE_SWING, PLAYER_SUBSTATE_SWING);
        } else {
            ScorePlayerLeapToPoint(self, self->boundObject->parent, rec->time - g_gameTime, &self->boundObject->pos, 0, &rec->pos, &rec->vec);
        }
        break;
    }
    // Leap to a climbing path.
    case 15:
        if (((OwnerSnapshotAttachment*)self->selfPoseSource)->time < g_gameTime) {
            SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_GRAB);
        }
        break;
    case 3:
        if (self->groundContact != 0) {
            SetPlayerState(self, ChoosePlayerNextState(self), -1);
        }
        break;
    }
    // A leap whose arc now needs too great a change of velocity is abandoned for a fall.
    if (self->subState < 16) {
        if (self->subState >= 9) {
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
    case 1:
        speedZ = g_jumpKind1SpeedBase * Fpu::Sqrt(self->gravityScale);
        break;
    case 4:
        speedZ = g_jumpKind4SpeedBase * Fpu::Sqrt(self->gravityScale);
        break;
    case 3:
        speedZ = g_jumpKind3SpeedBase * Fpu::Sqrt(self->gravityScale);
        break;
    case 0:
    case 2:
        speedZ = Fpu::Sqrt(MaxF(0.0f, ((self->worldPos.z - (self->groundContactPoint.z + g_jumpApexHeight)) + (self->worldPos.z - (self->groundContactPoint.z + g_jumpApexHeight))) * self->gravity.z));
        break;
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

// Gives the object's velocity with its z replaced by a clamped quadratic of it, but never below the
// original z.
void ComputeUpwardBoostVelocity(PlacedObject* self, Vec4* velocity)
{
    *velocity = self->velocity;
    f32 boosted = EvalClampedQuadratic(g_upwardBoostCurve, g_upwardBoostRange, velocity->z);
    velocity->z = boosted;
    velocity->z = (boosted >? self->velocity.z);
}

// The same with a second pair of constants.
void ComputeUpwardBoostVelocityUnitSlope(PlacedObject* self, Vec4* velocity)
{
    *velocity = self->velocity;
    f32 boosted = EvalClampedQuadratic(g_upwardBoostUnitSlopeCurve, g_upwardBoostUnitSlopeRange, velocity->z);
    velocity->z = boosted;
    velocity->z = (boosted >? self->velocity.z);
}

// Sets the link offset (0x50) of the global point object list.
void SetPointObjectListLinkOffset(void)
{
    SetListLinkOffset(&g_pointObjects, 0x50);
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
