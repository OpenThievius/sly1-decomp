// SPDX-License-Identifier: CC0-1.0
// From 0x17D248 to 0x17FE00: the player's mode 2 (StepPlayerInAir, ControlPlayerInAir,
// UpdatePlayerInAir) with its ledge contacts and jump velocities, then the point objects' list.
// Its name is ours, after the player's mode 2, which holds nearly all of its code.
#include "common.h"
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
struct BaseObject;

struct BaseObject;

struct BaseObject;


// Types other files define, named by the parameters of their functions declared here.
struct TargetHit;
struct TargetCurve;

// From 0x17D248 to colored_triangle_set: player helpers in VU0 code, the probe test func_0017DE88, and the
// point-object list of class 0x80. Its .data runs from 0x263E50 to 0x264094 (tuning floats the
// VU0 functions read, vectors, the probe segments and the list head g_pointObjects); its
// .rodata from 0x24B060 to 0x24B164 is the jump tables of its VU0 functions.

f32 D_00263E50 = 0.150000006f;
f32 D_00263E54 = 300.0f;
f32 D_00263E58 = 2.5f;
f32 D_00263E5C = 3.5f;
f32 D_00263E60 = 2.5f;
f32 D_00263E64 = 60.0f;
f32 D_00263E68 = 20.0f;
f32 D_00263E6C = 10.0f;
f32 D_00263E70 = 0.0700000003f;
f32 D_00263E74 = 0.300000012f;
f32 D_00263E78 = -750.0f;
f32 D_00263E7C = 5.0f;
f32 g_jumpKind1SpeedBase = 700.0f;
f32 g_jumpApexHeight = 245.0f;
f32 g_jumpKind3SpeedBase = 900.0f;
f32 g_jumpKind4SpeedBase = 800.0f;
f32 D_00263E90[4] = { 0.0f, 5.0f, 0.0f, 0.0f };
f32 D_00263EA0[4] = { 0.0f, 10.0f, 0.0f, 0.0f };
f32 D_00263EB0[4] = { 0.400000006f, 0.0f, 0.0f, 0.0f };
// The 22 segment ends func_0017DE88 transforms; func_00188700 loads each whole (lqc2).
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
f32 D_00264020 = 60.0f;
f32 D_00264024 = 70.0f;
f32 D_00264028 = 300.0f;
f32 g_coinSearchRadius = 500.0f;
f32 D_00264030 = 1000.0f;
f32 D_00264034 = 3000.0f;
f32 D_00264038[2] = { -150.0f, 150.0f };
f32 D_00264040 = 0.349999994f;
f32 D_00264044 = 0.349999994f;
f32 D_00264048[2] = { 10000.0f, 0.0f };
f32 D_00264050[4] = { 682.0f, 0.5f, 0.0f, 0.0f };
f32 D_00264060[4] = { -3.40282347e+38f, 682.0f, 0.0f, 0.0f };
f32 D_00264070[4] = { 682.0f, 1.0f, 0.0f, 0.0f };
f32 D_00264080[2] = { -3.40282347e+38f, 682.0f };
// size: list head of three words, link offset at +8 (0x50)
ObjectList g_pointObjects = {0};

extern f32 g_gameClock[];

// The step of PLAYER_STATE_AIR: turns toward the heading matrix, then by sub-state: 6 steers toward the
// stick's target position, 8 holds the player up against gravity until a marker of its animation
// and then steers to rest, 4 and 9 to 15 do nothing more, and the others push toward the stick's
// wanted ground velocity with a lift when falling too slowly.
void StepPlayerInAir(Player* self)
{
    Vec4 a;
    Vec4 b;
    TurnColliderTowardRotation(self, g_gameClock[2], &self->headingMatrix, &self->turnGain);
    switch (self->subState) {
    case PLAYER_SUBSTATE_LAUNCHED:
        if (0.0001f < self->stickLevel) {
            ComputePolarOffset((Vec3*)&a, self->stickHeading, self->stickLevel * self->jumpSpeed, 0.0f);
            Vu0::Q(b) = Vu0::Add(Vu0::Q(self->v2290), Vu0::Q(a));
            b.z = self->v150.z;
            SteerColliderTowardPosition(self, 0, 0, &b, D_00263E90, g_gameClock[2]);
        }
        break;
    case PLAYER_SUBSTATE_DIVE_COLLECTION: {
        f32 t0 = GetAnimationMarkerTime((Animation*)self->markerAnim, 0x1BA);
        f32 t1 = GetAnimationMarkerTime((Animation*)self->markerAnim, 0x1BB);
        if (((AnimationPlayer*)self->stateAnimPlayer)->time < t1) {
            Vu0::Q(a) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Scalar(-1.0f));
            AddColliderForce(self, &a);
        }
        if (((AnimationPlayer*)self->stateAnimPlayer)->time < t0) {
            b = g_zeroVector;
        } else {
            Vu0::Q(b) = Vu0::FromFloats(0.0f, 0.0f, self->v150.z);
        }
        SteerColliderTowardPosition(self, 0, 0, &b, D_00263EA0, g_gameClock[2]);
        break;
    }
    case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
    case 9:
    case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
    case PLAYER_SUBSTATE_LEAP_TO_RAIL:
    case PLAYER_SUBSTATE_LEAP_TO_CURVE:
    case PLAYER_SUBSTATE_LEAP_TO_POINT:
    case PLAYER_SUBSTATE_LEAP_TO_HOOK:
    case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
        break;
    default: {
        if (self->entryQueue != 0) {
            break;
        }
        Vec4 c;
        Mat3 m;
        Vec4 r;
        a = self->v150;
        a.z = 0.0f;
        const u128& fb = Vu0::Q(g_unitXVector);
        Vu0::Vec v = Vu0::Vec::Of(a);
        Vu0::Vec l = Vu0::Length(v);
        if (Vu0::ToFloat(l) < 0.0001f) {
            Vu0::Set(a, fb);
        } else {
            Vu0::Set(a, Vu0::DivX(v, l).q);
        }
        f32 len = Vu0::ToFloat(l);
        BuildBasisFromX(&a, &m);
        Vu0::Q(b) = Vu0::RotateTransposed(m, Vu0::Q(self->v2290));
        f32 s;
        f32 u;
        f32 x;
        if (self->subState == PLAYER_SUBSTATE_JUMP) {
            if (b.x < len) {
                s = D_00263E68;
            } else {
                s = D_00263E64;
            }
            u = D_00263E6C;
            x = b.x;
        } else {
            if (b.x < len) {
                s = D_00263E5C;
            } else {
                s = D_00263E58;
            }
            u = D_00263E60;
            x = b.x;
        }
        c.z = 0.0f;
        c.y = u * b.y;
        c.x = s * (x - len);
        if (self->subState != PLAYER_SUBSTATE_LAUNCHED) {
            f32 speed = self->gravityScale;
            if (self->v150.z < D_00263E78 * Fpu::Sqrt(speed)) {
                c.z = (D_00263E78 * Fpu::Sqrt(speed) - self->v150.z) * D_00263E7C;
            }
        }
        Vu0::Q(r) = Vu0::Rotate(m, Vu0::Q(c));
        AddColliderForce(self, &r);
        break;
    }
    }
}

extern f32 g_gameTime;

struct LeapCandidatePart {
    u8 pad000[0x100];
    Vec4 pos;                      // 0x100
    u8 pad110[0x140 - 0x110];
    Vec4 v140;                     // 0x140
    Vec4 v150;                     // 0x150
    u8 pad160[0x558 - 0x160];
    LeapCandidatePart* next;          // 0x558
    u8 pad55C[0x568 - 0x55C];
    f32 height;                     // 0x568
};
struct LeapCandidatePoint {
    u8 pad00[0x18];
    void* parent;                   // 0x18
    u8 pad1C[0x50 - 0x1C];
    LeapCandidatePoint* next;         // 0x50
    u8 pad54[0x58 - 0x54];
    f32 radius;                     // 0x58
};
struct LeapPoseRecord { u8 pad00[0x18]; f32 time; u8 pad1C[0x20 - 0x1C]; Vec4 aim; Vec4 land; };

static inline void StartPlayerLeap(Player* p, f32 t, const Vec4& aim, const Vec4& land)
{
    ((LeapPoseRecord*)p->selfPoseSource)->time = g_gameTime + t;
    ((LeapPoseRecord*)p->selfPoseSource)->aim = aim;
    ((LeapPoseRecord*)p->selfPoseSource)->aim.z += 75.0f;
    ((LeapPoseRecord*)p->selfPoseSource)->land = land;
    ((LeapPoseRecord*)p->selfPoseSource)->land.z = p->v150.z + t * p->gravity.z;
}

// v made a unit vector, or the fallback when shorter than 1e-4; its length.
static inline u128 NormalizeVectorOr(Vec4& v, const Vec4& fallback)
{
    u128 len = Vu0::Length(Vu0::Q(v));
    if (Vu0::ToFloat(len) < 0.0001f) {
        v = fallback;
    } else {
        Vu0::Q(v) = Vu0::DivX(Vu0::Q(v), len);
    }
    return len;
}

// The square of the distance from a to b on the ground plane.
static inline f32 GroundDistanceSquared(const Vec4& a, const Vec4& b)
{
    Vu0::Vec d = Vu0::Sub(Vu0::Vec::Of(a), Vu0::Vec::Of(b));
    return Vu0::ToFloat(Vu0::DotXY(d.q, d.q));
}

static inline f32 MinF(f32 a, f32 b) { return a <? b; }

// The pad control of PLAYER_STATE_AIR: sets the heading velocity from the stick (heading, level, jump
// speed), keeping the current ground speed when the stick leans against it in some sub-states. In
// the sub-states that may leap it looks for the cheapest target (a score of 1500 or less) among the
// parts and point objects within 600 units and leaps at it (sub-state 4 for a part, 9 for a point).
void ControlPlayerInAir(Player* p, PadRecord* pad)
{
    Vec4 aim;
    switch (p->subState) {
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
        ComputePolarOffset((Vec3*)&aim, p->stickHeading, p->stickLevel * p->jumpSpeed, 0.0f);
        Vu0::Q(p->headingVelocity) = Vu0::MulX(Vu0::RotateTransposed(p->headingMatrix, Vu0::Q(aim)), Vu0::Scalar(-1.0f));
        if ((p->subState != 0 || p->jumpStickPhase == 3) && p->steerKeepsDirection == 0) {
            Vec4 dir;
            Vec4 side;
            dir = p->v150;
            dir.z = 0.0f;
            f32 speed = Vu0::ToFloat(NormalizeVectorOr(dir, g_unitXVector));
            f32 d = SplitVectorAlongAxis(&aim, &dir, 0, &side);
            if (d < speed && speed * -0.25f < d) {
                Vu0::Q(aim) = Vu0::MulAddX(Vu0::Q(side), Vu0::Q(dir), Vu0::Scalar(speed));
            }
        }
        p->v2290 = aim;
        break;
    }
    switch (p->subState) {
    case 3:
        if (!(D_00263EB0[0] < g_gameTime - p->subStateStartTime)) {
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
        LeapCandidatePart* best = 0;
        LeapCandidatePoint* bestPoint = 0;
        f32 bestCost = 1500.0f;
        f32 bestT;
        f32 t;
        f32 cost;
        for (LeapCandidatePart* q = (LeapCandidatePart*)g_partList.head; q != 0; q = q->next) {
            if (360000.0f < GroundDistanceSquared(q->v140, p->v140)) {
                continue;
            }
            if (q->v140.z + q->height < p->v140.z) {
                continue;
            }
            ScorePlayerTargetPlacement(p, &p->v150, (BaseObject*)q, &q->v140, 0, &t, &cost, &aim, &land);
            if (bestCost < cost) {
                continue;
            }
            Vec4 rel;
            Vec4 dv;
            Vec4 end;
            f32 a;
            f32 b;
            Vu0::Q(rel) = Vu0::Sub(Vu0::Q(p->v140), Vu0::Q(q->pos));
            Vu0::Q(dv) = Vu0::Sub(Vu0::Q(p->v150), Vu0::Q(q->v150));
            Vu0::Q(end) = Vu0::MulAddX(Vu0::Q(rel), Vu0::Q(dv), Vu0::Scalar(MinF(0.25f, t)));
            rel.z = end.z = 0.0f;
            MeasurePointToSegment((Vec4*)&g_zeroVector, &rel, &end, &a, &b);
            if ((100.0f < b || a == 0.0f) && (25.0f < b || 0.0f < p->v150.z)) {
                continue;
            }
            best = q;
            bestPoint = 0;
            bestAim = aim;
            bestLand = land;
            bestT = t;
            bestCost = cost;
        }
        for (LeapCandidatePoint* q = (LeapCandidatePoint*)g_pointObjects.head; q != 0; q = q->next) {
            Vec4 pos;
            Vec4 vel;
            Vec4 rel;
            Vec4 dv;
            Vec4 dir;                      // a local the original declared and never used: retail leaves its 16-byte slot at 0xA0 untouched
            Vec4 end;
            f32 a;
            f32 b;
            ConvertPositionToWorld((BaseObject*)q, &pos);
            if (360000.0f < GroundDistanceSquared(pos, p->v140)) {
                continue;
            }
            ScorePlayerTargetPlacement(p, (Vec4*)&p->v150, (BaseObject*)q->parent, &pos, 0, &t, &cost, &aim, &land);
            if (bestCost < cost) {
                continue;
            }
            ComputeObjectMotionInFrame((PlacedObject*)q->parent, 0, &pos, &vel, 0, 0, 0);
            Vu0::Q(rel) = Vu0::Sub(Vu0::Q(p->v140), Vu0::Q(pos));
            Vu0::Q(dv) = Vu0::Sub(Vu0::Q(p->v150), Vu0::Q(vel));
            Vu0::Q(end) = Vu0::MulAddX(Vu0::Q(rel), Vu0::Q(dv), Vu0::Scalar(MinF(0.25f, t)));
            rel.z = end.z = 0.0f;
            MeasurePointToSegment((Vec4*)&g_zeroVector, &rel, &end, &a, &b);
            if ((b > q->radius || a == 0.0f) && (q->radius * 0.25f < b || 0.0f < p->v150.z)) {
                continue;
            }
            bestPoint = q;
            best = 0;
            bestAim = aim;
            bestLand = land;
            bestT = t;
            bestCost = cost;
        }
        if (best != 0) {
            if (p->state != 2 || p->subState != 5) {
                void* held = p->heldObject;
                if (held != best) {
                    InitContactPairFlags(p->world, (Collider*)best);
                    if (held != 0) {
                        InitContactPairFlags(p->world, (Collider*)held);
                    }
                }
                StartPlayerLeap(p, bestT, bestAim, bestLand);
                p->heldObject = best;
                SetPlayerState(p, PLAYER_STATE_AIR, PLAYER_SUBSTATE_LEAP_INTO_BARREL);
                return;
            }
        }
        if (bestPoint != 0) {
            StartPlayerLeap(p, bestT, bestAim, bestLand);
            p->leapTarget = bestPoint;
            SetPlayerState(p, PLAYER_STATE_AIR, 9);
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

// An edge of a mesh: the two vertices it joins and the two faces it lies between.


// An edge of a mesh as the ledge test reads it: the two vertices it joins and the two faces it lies
// between.
struct MeshEdgePair {
    s16 vertA;
    s16 vertB;
    s16 faceA;
    s16 faceB;
};

// For a mesh edge between a floor face (normal z over 0.7) and a wall face (under 0.55), gives in
// *out the horizontal unit normal of the edge on the side of the floor, and 1; any other edge gives
// 0.
s32 ComputeLedgeEdgeOffset(void* unused, Collider* c, MeshEdgePair* e, Vec4* out)
{
    CollisionMesh* mesh = &c->meshCopy;
    MeshFace* faces = (MeshFace*)mesh->faces;
    MeshFace* fa = &faces[e->faceA];
    MeshFace* fb = &faces[e->faceB];
    MeshFace* flat;
    if (0.7f < fa->normal.z && fb->normal.z < 0.55f) {
        flat = fb;
    } else if (fa->normal.z < 0.55f && 0.7f < fb->normal.z) {
        flat = fa;
    } else {
        return 0;
    }
    Vec4* verts = (Vec4*)mesh->verts;
    Vec4 d;
    Vec4 n;
    u128 vb = Vu0::Q(verts[e->vertB]);
    u128 va = Vu0::Q(verts[e->vertA]);
    Vu0::Q(d) = Vu0::Sub(vb, va);
    n.z = 0.0f;
    n.y = d.x;
    n.x = -d.y;
    Vu0::Set(n, Vu0::NormalizeOr(Vu0::Q(n), Vu0::Q(g_unitXVector)));
    if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(n), Vu0::Q(flat->normal))) < 0.0f) {
        Vu0::Q(n) = Vu0::MulX(Vu0::Q(n), Vu0::Scalar(-1.0f));
    }
    *out = n;
    return 1;
}



// Probes the surroundings of a ledge point: builds a frame at ctx from the direction in src and
// tests eleven fixed segments of it (g_probeSegmentEndpoints) against the contacted objects' parts.
// Gives 1 when at least two segments meet a surface with a normal over 0.7 and none of the first
// two (or one starting inside) meets anything; otherwise 0.
s32 TestProbeSegmentsAgainstColliders(Collider* self, void* ctx, Quad16* src)
{
    u8 buf[0x100] __attribute__((aligned(16)));
    Quad16& q = *(Quad16*)buf;
    q = *src;
    s32 hits = 0;
    // stack scratch: a frame and the segment spans, not an object
    BuildPerpendicularPair((Vec4*)&q, (Vec4*)(buf + 0x10), &g_unitZVector, &g_unitZVector);
    BuildMatrixFromRotationAndTranslation((const Vec4*)ctx, (const Mat3*)&q, (Mat4A*)(buf + 0x30));
    for (s32 i = 0; (u32)i < 0x16; i += 2) {
        TransformByMatrixWithW((const Quad16*)(buf + 0x30), &g_probeSegmentEndpoints[i], 1.0f, (Vec4*)(buf + 0x70));
        TransformByMatrixWithW((const Quad16*)(buf + 0x30), &g_probeSegmentEndpoints[i + 1], 1.0f, (Vec4*)(buf + 0x80));
        ContactRow03* n = self->contacts->head;
        while (n) {
            Collider* a = n->other;
            if (!(a->flags538 & 0x40000000000ULL)) {
                Collider* c = (Collider*)a->parts.head;
                while (c) {
                    if (!(c->flags538 & 0x80000000000ULL)) {
                        // stack scratch: the span buffer, not an object
                        if (CollectColliderSpans(c, (Vec4*)(buf + 0x70), (Vec4*)(buf + 0x80), 1, (ColliderSpan*)(buf + 0x90)) > 0) {
                            if (i < 4) return 0;
                            if (*(f32*)(buf + 0xD0) == 0.0f) return 0;
                            if (0.7f < *(f32*)(buf + 0xB8)) hits++;
                        }
                    }
                    c = (Collider*)c->link2E4.next;
                }
            }
            n = n->next;
        }
    }
    return hits >= 2;
}

struct EdgeNode : MeshEdgePair {
    EdgeNode* next8;
    EdgeNode* nextC;
};
struct EdgeGroup {
    u8 pad00[8];
    f32 f8;
    u8 padC[8];
    EdgeNode* list14;
    EdgeNode* list18;
};
struct KeyedPointSet;
struct KeyedEdge;
// Works out in *out the horizontal direction away from a ledge for a contact on part, by the
// contact's kind: 1 (a vertex) sums the ledge edges on that vertex, 3 (an edge) takes that edge's,
// 2 (a face group) sums its edges the tree reaches. Then it tests the probe segments at the point
// (TestProbeSegmentsAgainstColliders) and gives 1 when the ledge is usable.
s32 ComputeLedgeOffsetForContact(Collider* self, Collider* part, Vec4* point, s32 kind, void* arg, Vec4* out)
{
    u8 buf[0x100] __attribute__((aligned(16)));
    Vec4 gap;
    switch (kind) {
    case 1: {
        CollisionMesh* mesh = &part->meshCopy;
        u128 acc = Vu0::Q(g_zeroVector);
        s32 found = 0;
        s32 n = CollectEntriesForKey((KeyedPointSet*)mesh, (KeyedPointSet*)&part->tree, (Vec4*)arg - (Vec4*)mesh->verts, 0x40, (KeyedEdge**)buf);
        for (s32 i = 0; i < n; i++) {
            if (ComputeLedgeEdgeOffset(self, part, ((MeshEdgePair**)buf)[i], &gap) != 0) {
                found = 1;
                acc = Vu0::Add(acc, Vu0::Q(gap));
            }
        }
        if (found == 0) {
            return 0;
        }
        Vu0::Q(*out) = Vu0::NormalizeOr(acc, Vu0::Q(g_unitXVector));
        break;
    }
    case 3:
        if (ComputeLedgeEdgeOffset(self, part, (MeshEdgePair*)arg, out) == 0) {
            return 0;
        }
        break;
    case 2: {
        EdgeGroup* g = (EdgeGroup*)arg;
        if (g->f8 < 0.7f) {
            return 0;
        }
        u128 sum = Vu0::Q(g_zeroVector);
        s32 found = 0;
        Vec4* verts;
        for (EdgeNode* e = g->list14; e != 0; e = e->next8) {
            if (ComputeLedgeEdgeOffset(self, part, e, (Vec4*)buf) != 0) {
                verts = (Vec4*)part->meshCopy.verts;
                // stack scratch: the span buffer, not an object
                if (CollectTreeNodeSpans(self->tree.nodes, verts + e->vertA, verts + e->vertB, 0, 2, (ColliderSpan*)(buf + 0x10)) > 0) {
                    found = 1;
                    sum = Vu0::Add(sum, Vu0::Q(*(Vec4*)buf));
                }
            }
        }
        for (EdgeNode* e = g->list18; e != 0; e = e->nextC) {
            if (ComputeLedgeEdgeOffset(self, part, e, (Vec4*)buf) != 0) {
                verts = (Vec4*)part->meshCopy.verts;
                // stack scratch: the span buffer, not an object
                if (CollectTreeNodeSpans(self->tree.nodes, verts + e->vertA, verts + e->vertB, 0, 2, (ColliderSpan*)(buf + 0x10)) > 0) {
                    found = 1;
                    sum = Vu0::Add(sum, Vu0::Q(*(Vec4*)buf));
                }
            }
        }
        if (found == 0) {
            return 0;
        }
        Vu0::Q(*out) = Vu0::NormalizeOr(sum, Vu0::Q(g_unitXVector));
        break;
    }
    default:
        break;
    }
    return TestProbeSegmentsAgainstColliders(self, point, (Quad16*)out);
}

extern f32 g_gameTime;
extern f32 g_contactSideSigns[];
// Looks for a contact the player could grab as a ledge (not in the first 0.15 s of the state): of
// its vertex, edge and face contacts it keeps the highest one with a usable ledge
// (ComputeLedgeOffsetForContact) that the player is not moving away from and whose point is not
// just inside the other tree. Gives it with the side in *outEnd and the offset in *outPos, or null.
BodyContact* FindPlayerLedgeContact(Player* self, s32* outEnd, Vec4* outPos)
{
    Vec4 tmp;
    Vec4 p;
    BodyContact* c;
    if (g_gameTime - self->stateStartTime < 0.15f) {
        return 0;
    }
    BodyContact* best = 0;
    for (ContactRow03* row = self->contacts->head; row != 0; row = row->next) {
        for (c = row->head; c != 0; c = c->next) {
            s32 side = (Collider*)self != c->end[0].body;
            Collider* other = c->end[1 - side].part;
            Collider* v = other;
            while (v != 0 && (v->flags538 & (0xF000ULL << 24)) == 0) {
                v = (Collider*)v->parent;
            }
            if (v != 0 && (v->flags538 & (0xF000ULL << 24)) == (0x8000ULL << 22)) {
                continue;
            }
            s32 extra;
            switch (c->kind) {
            case 1:
                if (side == 0) {
                    continue;
                }
                extra = c->featureEnd0;
                break;
            case 3:
                if (side == 0) {
                    extra = c->featureEnd1;
                } else {
                    extra = c->featureEnd0;
                }
                break;
            case 2:
                if (side == 1) {
                    continue;
                }
                extra = c->featureEnd1;
                break;
            default:
                continue;
            }
            if (ComputeLedgeOffsetForContact(self, other, &c->end[1 - side].point, c->kind, (void*)extra, &tmp) == 0) {
                continue;
            }
            if ((self->stateBits & 2) == 0 || (c->end[1 - side].body->stateBits & 2) == 0) {
                NotifyContactEnds(self->world, 1, &c);
            }
            if (0.0f < g_contactSideSigns[side] * c->relativeVelocity.z) {
                continue;
            }
            Vu0::Q(p) = Vu0::MulAddX2(Vu0::Vec::Of(c->end[1 - side].point), Vu0::Vec::Of(tmp), Vu0::Vec::Scalar(-D_00264020),
                                      Vu0::Vec::Of(g_unitZVector), Vu0::Vec::ScalarAtCall(D_00264024)).q;
            if (FindPlaneTreeNodeForPoint(&p, other->tree.nodes) != 0) {
                continue;
            }
            if (best == 0 || !(c->end[1 - side].point.z < best->end[1 - side].point.z)) {
                *outEnd = side;
                *outPos = tmp;
                best = c;
            }
        }
    }
    return best;
}

// Gives state 0 normally; with the stick pushed, 1 when the six-way blend is set and 5 when only
// the eight-way blend is.
s32 ChoosePlayerNextState(Player* self)
{
    s32 r;
    if (0.0f < self->stickLevel) {
        if (self->sixWayBlend != 0) {
            r = 1;
        } else {
            r = self->eightWayBlend ? 5 : 0;
        }
    } else r = 0;
    return r;
}

void PushBackMemoryMark(void);
void PopBackMemoryMark(void);
// A hit CollectMeshHits gives (0x30 bytes): its point first.
struct MeshPointHit {
    Vec4 point;
    u8 pad10[0x30 - 0x10];
};
struct FaceRef;
struct MeshHitEntry;
struct ValueRange;
extern ObjectList g_aimSpotList;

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
        T* obj = *(T**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};

// v made unit length, or fallback when v is shorter than 0.0001, over vector values (as
// effect_spawner.cpp's): this function's search loop leaves cse2 a jump to change, so jump.c runs
// again after it and would turn the u128 NormalizeOr's arms into a preset of the fallback
// (docs/toolchain/conditional-moves.md); the copies of the vector values keep the arms.
static inline Vu0::Vec NormalizedOr(Vu0::Vec v, Vu0::Vec fallback)
{
    u128 len = Vu0::Length(v.q);
    if (Vu0::ToFloatMoved(len) < 0.0001f) {
        return fallback;
    }
    Vu0::Vec r;
    r.q = Vu0::DivX(v.q, len);
    return r;
}

// Dive Collection's landing: the class 0x75 objects near the player's ground contact point at 0x6A0
// (within 300, 500 under a class 0x58 parent, and within 150 up or down) and the colliders gathered
// around it (the attached ones whose mesh reaches the point within that height, or that are near
// enough themselves) are sent an event of ATTACK_KIND_DIVE_LANDING pushing away from the point.
void SendDiveLandingEvents(Player* self)
{
    f32 band[2];
    ListFrame fr;
    s32 count;
    Collider** list;
    AimSpot* n;
    s32 i;

    if (!IsObjectAttached((BaseObject*)self->slotObjects[3])) {
        return;
    }
    RecordCameraTimestamp(g_camera);
    PushBackMemoryMark();
    GatherCollidersInSphere(self->world, self, D_00264028, &self->v140, 0, 0, &count, &list);
    for (i = 0; i < count; i++) {
        list[i]->flags538 |= (u64)0x8000 << 47;
    }
    band[0] = self->groundContactPoint.z + D_00264038[0];
    band[1] = self->groundContactPoint.z + D_00264038[1];
    BeginListWalkFromFrame::Of(&fr, &g_aimSpotList);
    n = NextInList<AimSpot>::Of(&fr);
    while (n != 0) {
        ObjectEvent ev;
        Vec4 pos;
        f32 range = D_00264028;
        PlacedObject* p;
        s32 far;
        for (p = (PlacedObject*)n->parent; p != 0; p = (PlacedObject*)p->parent) {
            if ((p->desc->flags & 2) && (((Collider*)p)->flags538 & ((u64)0x8000 << 47))) {
                goto next;
            }
            if (IsObjectOfKind(p, PICKUP_CLASS_COIN)) {
                range = g_coinSearchRadius;
            }
        }
        GetObjectWorldPosition(n, &pos);
        far = range < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->groundContactPoint)),
                                                         Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->groundContactPoint))))) - n->radius;
        if (far) {
            goto next;
        }
        if (pos.z + n->radius < band[0] || band[1] < pos.z - n->radius) {
            goto next;
        }
        ev.Clear();
        ev.source = self;
        ev.target = n;
        {
            Vu0::Vec d = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(self->groundContactPoint));
            Vu0::Q(ev.pos) = Vu0::Q(pos);
            Vu0::Set(ev.velocity, Vu0::MulX(NormalizedOr(d, Vu0::Vec::Of(g_unitXVector)), Vu0::Vec::ScalarAtCall(D_00264030)).q);
            ev.strength = self->mass * D_00264034;
            ev.attackMask = ATTACK_KIND_DIVE_LANDING;
        }
        DeliverObjectEvent(&ev, 0, 0);
    next:
        n = NextInList<AimSpot>::Of(&fr);
    }
    for (i = 0; i < count; i++) {
        Collider* o = list[i];
        ObjectEvent ev;
        if (!IsObjectAttached(o)) {
            continue;
        }
        if (o->flags538 & ((u64)0x8000 << 25)) {
            s32 out = D_00264028 < Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(o->v140), Vu0::Q(self->groundContactPoint))))
                || o->v140.z + o->radius3CC < band[0] || band[1] < o->v140.z - o->radius3CC;
            if (out) {
                continue;
            }
        } else if (o->tree.nodes != 0) {
            MeshPointHit hits[32];
            s32 hitCount = CollectMeshHits(&self->groundContactPoint, D_00264028, o->tree.count2, (FaceRef*)o->tree.nodes, 0, &o->meshCopy, 32, (MeshHitEntry*)hits);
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
        ev.target = o;
        if (o->meshCopy.vertCount > 0) {
            ev.pos = ((Vec4*)o->meshCopy.verts)[RandomIntInRange(0, o->meshCopy.vertCount - 1)];
        } else {
            ev.pos = o->v140;
        }
        {
            Vu0::Vec d = Vu0::Sub(Vu0::Vec::Of(o->v140), Vu0::Vec::Of(self->groundContactPoint));
            Vu0::Set(ev.velocity, Vu0::MulX(NormalizedOr(d, Vu0::Vec::Of(g_unitXVector)), Vu0::Vec::ScalarAtCall(D_00264030)).q);
            ev.strength = self->mass;
            ev.strength *= D_00264034;
            ev.attackMask = ATTACK_KIND_DIVE_LANDING;
        }
        DeliverObjectEvent(&ev, 0, 0);
    }
    for (i = 0; i < count; i++) {
        list[i]->flags538 &= ~((u64)0x8000 << 47);
    }
    PopBackMemoryMark();
    g_activeListFrames = fr.prev;
}

void* AllocateBackMemory(s32 size);
// Whether the contacts hold the player down: the least-squares push of the contact normals
// against straight down (the Gram matrix of the normals, the dots with down, the bounded solve),
// summed from down; true when the sum still points up by more than 0.1.
// Each dot is stored with Vu0::StoreX: the qmfc2 is then a reload, in v0, and reload hands its
// registers out in turn (allocate_reload_reg starts after the last one it gave), so the copy of
// the spilled down vector after the solve takes v1 (docs/toolchain/reloads-and-stores.md,
// "A reload where ours had a pseudo").
s32 ShouldPlayerLaunchAtTarget(Player* self)
{
    Vec4 acc;
    ContactRow03* row;
    BodyContact* c;
    s32 n = 0;
    f32 now = g_gameTime;
    if (now - self->subStateStartTime < 1.0f) {
        return 0;
    }
    if (now - self->f2238 < 1.0f) {
        return 0;
    }
    self->f2238 = now;
    if (self->groundContact != 0) {
        return 0;
    }
    BodyContactTable* ct = self->contacts;
    if (ct != 0) {
        for (row = ct->head; row != 0; row = row->next) {
            for (c = row->head; c != 0; c = c->next) {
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
    f32* p = gram;
    for (row = self->contacts->head; row != 0; row = row->next) {
        for (c = row->head; c != 0; c = c->next) {
            Vu0::Vec na = Vu0::Vec::Of(c->normal);
            if (c->end[0].body != (Collider*)self) {
                na = Vu0::MulX(na, Vu0::Vec::Scalar(-1.0f));
            }
            for (ContactRow03* rb = self->contacts->head; rb != 0; rb = rb->next) {
                for (BodyContact* b = rb->head; b != 0; b = b->next) {
                    Vu0::Vec nb = Vu0::Vec::Of(b->normal);
                    if (b->end[0].body != (Collider*)self) {
                        nb = Vu0::MulX(nb, Vu0::Vec::Scalar(-1.0f));
                    }
                    Vu0::StoreX(*p, Vu0::Dot(na, nb).q);
                    p++;
                }
            }
        }
    }
    p = rhs;
    for (row = self->contacts->head; row != 0; row = row->next) {
        for (c = row->head; c != 0; c = c->next) {
            Vu0::Vec na = Vu0::Vec::Of(c->normal);
            if (c->end[0].body != (Collider*)self) {
                na = Vu0::MulX(na, Vu0::Vec::Scalar(-1.0f));
            }
            Vu0::StoreX(*p, Vu0::Dot(na, down).q);
            p++;
        }
    }
    SolveActiveSetSystem(n, (u8*)gram, rhs, sol);
    Vu0::Q(acc) = down.q;
    p = sol;
    for (row = self->contacts->head; row != 0; row = row->next) {
        for (c = row->head; c != 0; c = c->next) {
            Vu0::Vec na = Vu0::Vec::Of(c->normal);
            if (c->end[0].body != (Collider*)self) {
                na = Vu0::MulX(na, Vu0::Vec::Scalar(-1.0f));
            }
            Vu0::Q(acc) = Vu0::MulAddX(Vu0::Vec::Of(acc), na, Vu0::Vec::Scalar(*p++)).q;
        }
    }
    PopBackMemoryMark();
    return -0.1f < acc.z;
}

extern f32 D_00263E50;
extern f32 D_00263E54;
extern f32 D_00263E70;
extern f32 D_00263E74;
extern f32 D_00264040;
extern f32 D_00264044;
extern f32 D_00264048[2];
void EvaluateHermiteVectorSegment(f32 dur, f32 t, f32 k, const Vec4* p0, const Vec4* m0, const Vec4* p1, const Vec4* m1, Vec4* pos, Vec4* vel, Vec4* acc);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern f32 g_gameTime;
extern f32 g_gameClock[];
extern u16 D_00262D18;

struct LeapPoseSource { u8 pad00[0x18]; f32 time; u8 pad1C[0x20 - 0x1C]; Vec4 aim; Vec4 land; };
struct LeapTrack;
struct LeapTrackClass { void* m0; void (*m1)(LeapTrack* self, f32 t, Vec4* out, s32 a); };
struct LeapTrack { LeapTrackClass* desc; };
struct LeapTrackOwner { u8 pad00[0x18]; void* frame; u8 pad1C[0x34 - 0x1C]; LeapTrack* track; };
struct LeapTargetObject { u8 pad00[0x18]; void* frame; u8 pad1C[0x40 - 0x1C]; union { Vec4 pos; s32 curveAttachKind; }; u8 pad50[0x58 - 0x50]; s32 pointAttachKind; };
struct AnimationPlayerClock { u8 pad00[0x14]; f32 f14; f32 f18; };

// The airborne player's step. Each leap state reads the game clock through a pointer of its own,
// formed before the leap record is loaded, as retail's order shows; state 6's test is written with
// named values so that cross-jumping merges it into state 7's compare.
void UpdatePlayerInAir(Player* p)
{
    Vec4 at;
    Vec4 b;
    Vec4 c;
    s32 end;
    if (p->caneMode == PLAYER_CANE_MODE_NONE) {
        switch (p->subState) {
        case 13:
            ((void (*)(void*, s32, f32*, f32))PlaceOnTargetPoint)(p->targetPoint, 0, &p->heading, p->targetPointPlace);
            break;
        case 12:
            ((void (*)(void*, s32, f32*, f32))PlaceOnTargetCurve)(p->targetCurve, 0, &p->heading, p->targetCurvePos);
            break;
        default:
            if (D_00263E54 < Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(p->v150), Vu0::Q(p->v150))))) {
                p->heading = ArctangentOfRatio(p->v150.y, p->v150.x);
            }
            break;
        case 0:
            p->heading = p->stickHeading;
            break;
        case 7:
        case 8:
            break;
        }
    } else if (AimPlayerAtTarget(p) == 0) {
        p->heading = p->stickHeading;
    }
    switch (p->jumpStickPhase) {
    case 0:
        if (p->stickLevel == 1.0f) {
            p->jumpStickPhase = 1;
            p->stickFullTime = g_gameTime;
        } else if (D_00263E70 < g_gameTime - p->jumpStartTime) {
            p->steerKeepsDirection = 1;
        }
        break;
    case 1:
        if (p->stickLevel < 1.0f) {
            p->jumpStickPhase = 2;
            p->stickReleaseTime = g_gameClock[1];
            if (g_gameClock[1] - p->stickFullTime < D_00263E74) {
                p->steerKeepsDirection = 1;
            }
        }
        break;
    case 3:
        if (0.0f < p->stickLevel) {
            p->steerKeepsDirection = 1;
        }
        break;
    }
    BodyContact* hit = FindPlayerLedgeContact(p, &end, &at);
    if (hit != 0) {
        ContactEnd03* e = &hit->end[1 - end];
        void* part = e->part;
        p->ledgeCollider = part;
        TransformPointBetweenFrames(0, (PlacedObject*)part, &e->point, (Vec4*)p->ledgeLocalPoint);
        p->ledgeKind = hit->kind;
        s32 key;
        if (end == 0) {
            key = hit->featureEnd1;
        } else {
            key = hit->featureEnd0;
        }
        p->ledgeKey = key;
        p->ledgeOffset = at;
        SetPlayerState(p, PLAYER_STATE_LEDGE_HANG, PLAYER_SUBSTATE_NONE);
        return;
    }
    if (ShouldPlayerLaunchAtTarget(p) != 0) {
        TossPlayerAtTarget(p, 0, 0.0f);
        return;
    }
    switch (p->subState) {
    case 0:
        if (p->v150.z < 0.0f) {
            SetPlayerState(p, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        } else if (D_00263E50 < g_gameTime - p->subStateStartTime) {
            if (!(D_00262D18 & 0x40) && p->jumpStickPhase != 3) {
                p->steerKeepsDirection = 1;
            }
            SetPlayerState(p, PLAYER_STATE_AIR, PLAYER_SUBSTATE_JUMP_RISE);
        }
        break;
    case 1:
    case 5:
        if (p->groundContact != 0 && 0.15f < g_gameTime - p->stateStartTime) {
            SetPlayerState(p, ChoosePlayerNextState(p), -1);
        } else if (p->v150.z < 0.0f) {
            SetPlayerState(p, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        }
        break;
    case 6:
        if (p->groundContact != 0) {
            f32 k = 0.15f;
            f32 t0 = p->stateStartTime;
            if (k < g_gameTime - t0) {
                SetPlayerState(p, ChoosePlayerNextState(p), -1);
            }
        }
        break;
    case 2:
        if (p->groundContact != 0) {
            SetPlayerState(p, ChoosePlayerNextState(p), -1);
        }
        break;
    case 4: {
        const f32* clock = g_gameClock;
        LeapPoseSource* rec = (LeapPoseSource*)p->selfPoseSource;
        if (rec->time < clock[1]) {
            p->contextMode = PLAYER_CONTEXT_MODE_BARREL;
            SetPlayerState(p, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        ComputeObjectFrameAtTime((PlacedObject*)p->heldObject, 0, rec->time - g_gameClock[1], &b, 0, &c, 0);
        ((LeapPoseSource*)p->selfPoseSource)->aim = b;
        ((LeapPoseSource*)p->selfPoseSource)->aim.z += 75.0f;
        ((LeapPoseSource*)p->selfPoseSource)->land = c;
        ((LeapPoseSource*)p->selfPoseSource)->land.z = p->v150.z + (((LeapPoseSource*)p->selfPoseSource)->time - g_gameClock[1]) * p->gravity.z;
        break;
    }
    case 7:
        if (p->groundContact != 0 && D_00264040 < g_gameTime - p->subStateStartTime) {
            SetPlayerState(p, ChoosePlayerNextState(p), -1);
        }
        break;
    case 8:
        if (p->groundContact != 0 && D_00264044 < g_gameTime - p->subStateStartTime) {
            f32 t = GetAnimationMarkerTime((Animation*)p->markerAnim, 0x1BB);
            if (((AnimationPlayerClock*)p->stateAnimPlayer)->f14 < t) {
                SendDiveLandingEvents(p);
                SeekAnimationPlayer((AnimationPlayer*)p->stateAnimPlayer, 0, t, ((AnimationPlayerClock*)p->stateAnimPlayer)->f18);
            }
        }
        break;
    case 9: {
        const f32* clock = g_gameClock;
        LeapPoseSource* rec = (LeapPoseSource*)p->selfPoseSource;
        if (rec->time < clock[1]) {
            SetPlayerState(p, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            break;
        }
        b = ((LeapTargetObject*)p->leapTarget)->pos;
        c = g_zeroVector;
        TransformPointAtTime((PlacedObject*)(((LeapTargetObject*)p->leapTarget)->frame), 0, rec->time - g_gameClock[1], &b, 0, &c, 0);
        ((LeapPoseSource*)p->selfPoseSource)->aim = b;
        ((LeapPoseSource*)p->selfPoseSource)->aim.z += 75.0f;
        ((LeapPoseSource*)p->selfPoseSource)->land = c;
        ((LeapPoseSource*)p->selfPoseSource)->land.z = p->v150.z + (((LeapPoseSource*)p->selfPoseSource)->time - g_gameClock[1]) * p->gravity.z;
        break;
    }
    case 10: {
        const f32* clock = g_gameClock;
        LeapPoseSource* rec = (LeapPoseSource*)p->selfPoseSource;
        if (rec->time < clock[1]) {
            p->contextMode = PLAYER_CONTEXT_MODE_SPIRE;
            SetPlayerState(p, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        b = ((LeapTargetObject*)p->targetNode)->pos;
        c = g_zeroVector;
        TransformPointAtTime((PlacedObject*)(((LeapTargetObject*)p->targetNode)->frame), 0, rec->time - g_gameClock[1], &b, 0, &c, 0);
        ((LeapPoseSource*)p->selfPoseSource)->aim = b;
        ((LeapPoseSource*)p->selfPoseSource)->aim.z += 75.0f;
        ((LeapPoseSource*)p->selfPoseSource)->land = c;
        ((LeapPoseSource*)p->selfPoseSource)->land.z = p->v150.z + (((LeapPoseSource*)p->selfPoseSource)->time - g_gameClock[1]) * p->gravity.z;
        break;
    }
    case 11: {
        const f32* clock = g_gameClock;
        LeapPoseSource* rec = (LeapPoseSource*)p->selfPoseSource;
        if (rec->time < clock[1]) {
            p->contextMode = PLAYER_CONTEXT_MODE_RAIL;
            SetPlayerState(p, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        LeapTrack* t = ((LeapTrackOwner*)p->targetTrack)->track;
        if (t->desc->m1 != 0) {
            t->desc->m1(t, p->trackPos, &b, 0);
        }
        TransformPointAtTime((PlacedObject*)(((LeapTrackOwner*)p->targetTrack)->frame), 0, ((LeapPoseSource*)p->selfPoseSource)->time - g_gameClock[1], &b, 0, 0, 0);
        ((LeapPoseSource*)p->selfPoseSource)->aim = b;
        ((LeapPoseSource*)p->selfPoseSource)->aim.z += 75.0f;
        break;
    }
    case 13: {
        const f32* clock = g_gameClock;
        LeapPoseSource* rec = (LeapPoseSource*)p->selfPoseSource;
        if (rec->time < clock[1]) {
            p->contextMode = ((LeapTargetObject*)p->targetPoint)->pointAttachKind;
            SetPlayerState(p, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        PlaceOnTargetPoint((TargetPoint*)p->targetPoint, &b, 0, p->targetPointPlace);
        TransformPointBetweenFrames(0, (PlacedObject*)(((LeapTargetObject*)p->targetPoint)->frame), &b, &b);
        c = g_zeroVector;
        TransformPointAtTime((PlacedObject*)(((LeapTargetObject*)p->targetPoint)->frame), 0, ((LeapPoseSource*)p->selfPoseSource)->time - g_gameClock[1], &b, 0, &c, 0);
        ((LeapPoseSource*)p->selfPoseSource)->aim = b;
        ((LeapPoseSource*)p->selfPoseSource)->aim.z += 75.0f;
        ((LeapPoseSource*)p->selfPoseSource)->land = c;
        ((LeapPoseSource*)p->selfPoseSource)->land.z = p->v150.z + (((LeapPoseSource*)p->selfPoseSource)->time - g_gameClock[1]) * p->gravity.z;
        break;
    }
    case 12: {
        const f32* clock = g_gameClock;
        LeapPoseSource* rec = (LeapPoseSource*)p->selfPoseSource;
        if (rec->time < clock[1]) {
            p->contextMode = ((LeapTargetObject*)p->targetCurve)->curveAttachKind;
            SetPlayerState(p, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
            break;
        }
        PlaceOnTargetCurve((TargetCurve*)p->targetCurve, &b, 0, p->targetCurvePos);
        TransformPointBetweenFrames(0, (PlacedObject*)(((LeapTargetObject*)p->targetCurve)->frame), &b, &b);
        c = g_zeroVector;
        TransformPointAtTime((PlacedObject*)(((LeapTargetObject*)p->targetCurve)->frame), 0, ((LeapPoseSource*)p->selfPoseSource)->time - g_gameClock[1], &b, 0, &c, 0);
        ((LeapPoseSource*)p->selfPoseSource)->aim = b;
        ((LeapPoseSource*)p->selfPoseSource)->aim.z += 75.0f;
        ((LeapPoseSource*)p->selfPoseSource)->land = c;
        ((LeapPoseSource*)p->selfPoseSource)->land.z = p->v150.z + (((LeapPoseSource*)p->selfPoseSource)->time - g_gameClock[1]) * p->gravity.z;
        break;
    }
    case 14: {
        LeapPoseSource* rec = (LeapPoseSource*)p->selfPoseSource;
        if (rec->time < g_gameTime) {
            SetPlayerState(p, PLAYER_STATE_SWING, PLAYER_SUBSTATE_SWING);
        } else {
            ScorePlayerLeapToPoint(p, (BaseObject*)(((LeapTrackOwner*)p->boundObject)->frame), rec->time - g_gameTime, &((LeapTargetObject*)p->boundObject)->pos, 0, &rec->aim, &rec->land);
        }
        break;
    }
    case 15:
        if (((LeapPoseSource*)p->selfPoseSource)->time < g_gameTime) {
            SetPlayerState(p, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_GRAB);
        }
        break;
    case 3:
        if (p->groundContact != 0) {
            SetPlayerState(p, ChoosePlayerNextState(p), -1);
        }
        break;
    }
    if (p->subState < 16) {
        if (p->subState >= 9) {
            f32 t = ((LeapPoseSource*)p->selfPoseSource)->time - g_gameClock[1] + g_gameClock[2];
            EvaluateHermiteVectorSegment(t, 0.0f, 1.0f, &p->pos, &p->v150, &((LeapPoseSource*)p->selfPoseSource)->aim, &((LeapPoseSource*)p->selfPoseSource)->land, 0, 0, &b);
            EvaluateHermiteVectorSegment(t, t, 1.0f, &p->pos, &p->v150, &((LeapPoseSource*)p->selfPoseSource)->aim, &((LeapPoseSource*)p->selfPoseSource)->land, 0, 0, &c);
            if (D_00264048[0] < (Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(b))) + Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(c)))) * (t * 0.5f)) {
                SetPlayerState(p, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            }
        }
    }
}


// Solves for the time at which a ballistic path (start a with velocity b, the player's gravity)
// reaches the height of c. Gives 1 and the larger root when it is positive, else 0.
s32 SolveArrivalTimeAtHeight(Player* self, Vec4* a, Vec4* b, Vec4* c, Vec4* d, f32* out)
{
    f32 roots[2];
    s32 count = SolveQuadratic(self->gravity.z * 0.5f, b->z - d->z, a->z - c->z, roots);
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
    *out = roots[0];
    return 1;
}

static inline f32 MaxF(f32 a, f32 b) { return a >? b; }

// The state test with two equal arms is retail's: its dead `li v1,3` and `lw v0,0x2220` are
// what reorg leaves of a compare with 3 once the arms' repeated stores are deleted, and its
// join is why out->z is read again from memory for the max (docs/TOOLCHAIN.md, CSE).
void ComputePlayerJumpVelocity(Player* self, Vec4* out)
{
    f32 z;
    switch (self->jumpKind) {
    case 1:
        z = g_jumpKind1SpeedBase * Fpu::Sqrt(self->gravityScale);
        break;
    case 4:
        z = g_jumpKind4SpeedBase * Fpu::Sqrt(self->gravityScale);
        break;
    case 3:
        z = g_jumpKind3SpeedBase * Fpu::Sqrt(self->gravityScale);
        break;
    case 0:
    case 2:
        z = Fpu::Sqrt(MaxF(0.0f, ((self->v140.z - (self->groundContactPoint.z + g_jumpApexHeight)) + (self->v140.z - (self->groundContactPoint.z + g_jumpApexHeight))) * self->gravity.z));
        break;
    }
    *out = self->v150;
    out->z = z;
    if (self->state == PLAYER_STATE_SWING) {
        out->z = z;
    } else {
        out->z = z;
    }
    out->z = out->z >? self->v150.z;
}

static inline f32 EvalClampedQuadratic(const f32* poly, const f32* range, f32 z)
{
    f32 v = poly[0] + z * (poly[1] + z * poly[2]);
    f32 lo = range[0];
    f32 hi = range[1];
    if (v < lo) {
        v = lo;
    } else if (hi < v) {
        v = hi;
    }
    return v;
}

// Gives the object's velocity with its z replaced by a clamped quadratic of it, but never below the
// original z.
void ComputeUpwardBoostVelocity(PlacedObject* self, Vec4* out)
{
    *out = self->v150;
    f32 z = EvalClampedQuadratic(D_00264050, D_00264060, out->z);
    out->z = z;
    out->z = (z >? self->v150.z);
}
// The same with a second pair of constants.
void ComputeUpwardBoostVelocityUnitSlope(PlacedObject* self, Vec4* out)
{
    *out = self->v150;
    f32 z = EvalClampedQuadratic(D_00264070, D_00264080, out->z);
    out->z = z;
    out->z = (z >? self->v150.z);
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
