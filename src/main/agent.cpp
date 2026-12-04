// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "hit_kind.h"
#include "player_state.h"
#include "agent_state.h"
#include "game_progress.h"
#include "asm_functions.h"
#include "shapes.h"
#include "vu0.h"
#include "object_message.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "fpu.h"
#include "globals.h"
#include "agent_squad.h"
#include "flag_table.h"
#include "node_query.h"
#include "state_reset_object.h"
#include "object_pool.h"
#include "animation.h"
#include "attachment.h"
#include "aim_blend_grid.h"
#include "hit_request.h"
#include "anim_curve.h"
#include "vu0.h"
#include "object_finder.h"
#include "functions/agent.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/curve_segment.h"
#include "functions/effect_spawner.h"
#include "functions/flagged_object.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/object_pool.h"
#include "functions/oscillator.h"
#include "functions/path_follower.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/sound_system.h"
#include "functions/switched_collider.h"
#include "functions/turning_collider.h"
#include "functions/warp_menu.h"
#include "functions/world_contacts.h"
struct GraphQueryOwner;

struct World;


// Types other files define, named by the parameters of their functions declared here.
struct ObjectLink;
struct TargetBinding;

extern f32 g_gameTime[];

// A quadratic in t (c[0] + t * (c[1] + t * c[2])) on 16 bytes, as in hit_count_collider: the file's
// .data starts on 16 (0x274C18 to 0x274C20 is padding after the previous file's), and 0x274C54
// to 0x274C5F is the quadratic's own.
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

struct __attribute__((aligned(16))) PaddedQuadratic { f32 c[3]; };

// The file's .data, in retail's order; its assembly reads the quadratics.
s32 g_agentLoadLinks[4] = { 2, 0x195, 0x87C, 0 };
s32 g_agentStartLinks[8] = { 2, 0x194, 0x750, 6, 0x50, 0x734, 0, 0 };
PaddedQuadratic g_agentTurnBlendCoefficients = { { 1.0f, -1.0f, 0.0f } };
PaddedQuadratic g_agentSteerBlendCoefficients = { { 0.0f, 0.0f, 1.0f } };
PaddedQuadratic g_agentSteerRatesA = { { 0.0f, 15.0f, 1.5f } };
PaddedQuadratic g_agentSteerRatesB = { { 0.0f, 2.5f, 0.25f } };
float g_agentGoalFarDistance = 40.0f;
float g_agentFacingFarDistance = 50.0f;
float g_agentPathRetryDelay[2] = {0.5f, 0.0f};
PaddedQuadratic g_agentPitchDistanceCoefficients = { { 1.0f, -0.00100000005f, 0.0f } };
PaddedQuadratic g_agentPitchDistanceLimits = { { 0.25f, 1.0f, 0.0f } };
PaddedQuadratic g_agentPitchHeightCoefficients = { { 0.0f, 0.00499999989f, 0.0f } };
float g_agentPitchHeightLimits[2] = {0.0f, 1.0f};
float g_agentPitchScale[2] = {1.0f, 0.0f};
PaddedQuadratic g_agentTargetRangeCoefficients = { { 0.0f, 0.00499999989f, 0.0f } };
float g_agentLeadTime = 0.349999994f;
f32 g_agentDisabledContactFriction = 0.85f;
f32 g_agentDisabledContactBounce[1] = { 0 };
float g_agentHitVelocityBoost = 0.25f;
float g_agentHitMinUpSpeed = 700.0f;
float g_agentHitMaxSpeed = 1200.0f;
f32 g_agentSearchTimeRange[2] = { 0.0f, 4.0f };
f32 g_agentAlertReactDelayRange[2] = { 0.0f, 1.5f };
f32 g_agentLoseTargetDelayRange[2] = { 0.0f, 0.3f };
float g_agentSquadSearchSpacing[2] = {700.0f, 0.0f};
float g_agentSquadSearchAngleJitter[2] = {-0.200000003f, 0.200000003f};
PaddedQuadratic g_agentSquadSearchRadiusScale = { { 0.800000012f, 1.20000005f, 0.0f } };

extern u8 g_flagTable[];

// Set-up of a new agent after the turning collider's: state and path graph id are none (-1), the
// target range is up to 300, the retarget delay 0.2 to 0.5 s, the angle limit 0.1745 rad (10
// degrees), all 17 state and secondary clip ids are -1, a flag table index is taken, gravity scale
// is 1.5 and the state deadlines are set to the largest float (never).
void InitAgent(Agent* self)
{
    InitTurningCollider(self);
    f32 c300 = 300.0f;
    self->state = -1;
    self->pathGraphId = -1;
    self->flags538 = (self->flags538 & ~((u64)0xF0 << 32)) | ((u64)1 << 37);
    self->attackRangeMax = c300;
    self->attackCooldownMin = 0.2f;
    self->attackCooldownMax = 0.5f;
    self->attackAngleLimit = 0.17453294f;
    self->attackRangeMin = 0;
    s32 i;
    for (i = 16; i >= 0; i--) self->stateClips[i].id = -1;
    f32* s3 = &self->leapFractionRange;
    f32* s4 = (f32*)&self->tauntDelayMin;
    s32 m = -1;
    for (i = 16; i >= 0; i--) self->secondaryClips[i].id = m;
    f32 one = 1.0f;
    s32 r = TakeFlagTableIndex((FlagTable*)g_flagTable);
    s32 s1 = 1;
    s32 s0 = -1;
    self->defeatedFlagIndex = r;
    self->flags538 = (self->flags538 & ~((u64)0xF0 << 32)) | ((u64)1 << 37);
    self->usesStartPhase = s1;
    self->secondaryTargetKey = s0;
    self->fB30 = one;
    self->coinDropCount = s0;
    SetSwitchedColliderEnabled(self, 0);
    f32 d = 3.4028235e+38f;
    self->gravityScale = 1.5f;
    self->startPhase = -1.0f;
    self->leapFractionRange = one;
    self->copySource = self;
    self->tauntTime = d;
    self->loseTargetTime = d;
    self->tint[3] = 0x20;
    s3[1] = 2.5f;
    self->tauntDelayMin = 0;
    s4[1] = 0.8f;
    self->bindingKey = s0;
    *(f32*)&self->fBD0 = one;
    self->fadesOut = s1;
    self->contactValue = 1.25f;
    self->turnsToPush = s1;
}

struct BufferedStream;
struct Collider;
void ResolveObjectLinks(BaseObject* self, s32 count, ObjectLink* item);

// Slot 10 of the agent: loads the collider, resolves its links and then the state and secondary
// clips.
void LoadAgent(Agent* self, void* a1)
{
    LoadCollider(self, (BufferedStream*)a1);
    ResolveObjectLinks(self, 1, (ObjectLink*)g_agentLoadLinks);
    ResolveAgentClips(self);
    ResolveAgentSecondaryClips(self);
}


// Slot 9 of the agent: copies as a switched collider but keeps its own flag index and squad,
// and remembers the object it was copied from.
void CopyAgent(Agent* self, void* src)
{
    s32 b = self->defeatedFlagIndex;
    s32 a = (s32)self->squad;
    CopySwitchedCollider(self, (SwitchedCollider*)src);
    self->defeatedFlagIndex = b;
    self->squad = (void*)a;
    self->copySource = src;
}

void PostLoadPlacedObject(PlacedObject* self);

// Slot 15 of the agent: after loading, looks up the path graph, the secondary target and the member
// group by their ids (or builds the group when none is given).
void PostLoadAgent(Agent* self)
{
    s32 v;
    PostLoadPlacedObject(self);
    if (self->pathGraphId != -1) {
        self->pathGraph = (PointGraphObject*)FindFirstObjectByIdMode4(self->world, self->pathGraphId, self);
    }
    if (self->secondaryTargetKey != -1) {
        PickAgentSecondaryTarget(self);
    }
    v = self->hasMemberGroupId;
    if (v != 0) {
        if (self->memberGroupId != -1) {
            self->memberGroup = FindFirstObjectById(self->world, 0x101, self->memberGroupId, self);
        }
    } else {
        FindOrBuildMemberGroup((void**)&self->memberGroup, self);
    }
}

// Takes the agent out of its parent's list (slot 3); StartAgent queues it for agents whose flag
// table bit is set.
void RemoveAgentFromParent(Agent* self)
{
    self->desc->m03(self);
}

void AppendQueuedCall(World* self, void* code, void* arg, s32 c, s32 d);

extern u8 g_flagTable[];

// The agent's start method: resolves its links and clips, creates a squad (adding itself)
// when it has none, takes the first secondary clip as its followed mesh, resolves its mesh key
// objects and target pool, enters state 0 and, if its flag table bit is already set, queues its own
// removal from the world.
void StartAgent(Agent* self)
{
    StartTurningCollider(self);
    ResolveObjectLinks(self, 2, (ObjectLink*)g_agentStartLinks);
    if (self->squad == 0) {
        void* t = CreateAgentSquad(self->world);
        self->squad = t;
        AddAgentSquadMember((AgentSquad*)t, self);
    }
    ResolveAgentClips(self);
    for (s32 i = 0; i < 17; i++) {
        void* item = self->secondaryClips[i].obj;
        if (item != 0) {
            self->followedMesh = item;
            self->defaultSecondaryClip = item;
            self->desc03()->m34(self, item, 1);
            break;
        }
    }
    s32 j = 0;
    if (self->attackPartCount > 0) {
        u64 bit = 0x8000;
        bit <<= 28;
        AgentMeshKey* e = self->attackParts;
        do {
            Collider* o = (Collider*)FindFirstObjectById(self->world, 0x101, e->key, self);
            e->obj = o;
            if (o != 0) {
                o->flags538 |= bit;
                ((Collider*)e->obj)->desc->m03((Collider*)e->obj);
            }
            e++;
            j++;
        } while (j < self->attackPartCount);
    }
    if (self->hasProjectilePoolId != 0) {
        if (self->projectilePoolId != -1) {
            self->projectilePool = FindFirstObjectById(self->world, 0x101, self->projectilePoolId, self);
        }
    } else {
        self->projectilePool = FindFirstObjectByIdGathered(self->world, 0x101, 0x8C, self);
    }
    SetTurningColliderGravityScale(self, self->gravityScale);
    ChangeAgentState(self, AGENT_STATE_DECIDE, 0);
    if (TestFlagTableBit((FlagTable*)g_flagTable, self->defeatedFlagIndex)) {
        AppendQueuedCall(self->world, (void*)RemoveAgentFromParent, self, 0, 0);
    }
}


// Slot 56 of the agent: true when the base test says so, when obj is in the target set, or in state
// 0xB when obj lacks flag bit 55.
s32 TestAgentMayContact(Agent* self, Collider* obj)
{
    if (TestCollidersMayContact(self, obj) != 0) {
        return 1;
    }
    if (self->projectilePool != 0) {
        if (IsObjectInPool((ObjectPool*)self->projectilePool, obj) != 0) {
            return 1;
        }
    }
    if (self->state == AGENT_STATE_DEFEATED) {
        if ((obj->flags538 & ((u64)1 << 55)) == 0) {
            return 1;
        }
    }
    return 0;
}


// Slot 6 of the agent: registers as a switched collider and joins its squad.
void RegisterAgent(Agent* self)
{
    RegisterSwitchedCollider(self);
    if (self->squad != 0) {
        AddAgentSquadMember((AgentSquad*)self->squad, self);
    }
}


void StopAnimationPlayer(AnimationPlayer* self);

// Slot 7 of the agent: ends its two animation players, leaves its squad and clears its
// requests and deadlines (to the largest float).
void UnregisterAgent(Agent* self)
{
    UnregisterSwitchedCollider(self);
    if (self->statePlayer != 0) {
        StopAnimationPlayer(self->statePlayer);
        self->statePlayer = 0;
    }
    if (self->mainPlayer != 0) {
        StopAnimationPlayer(self->mainPlayer);
        self->mainPlayer = 0;
    }
    if (self->squad != 0) {
        RemoveAgentSquadMember((AgentSquad*)self->squad, self);
    }
    self->requestBits = 0;
    self->pathValid = 0;
    self->nextAttackTime = 0;
    self->arrivalTime = 0;
    self->searchEndTime = 3.4028235e+38f;
    self->alertReactTime = 3.4028235e+38f;
    self->tauntTime = 3.4028235e+38f;
    self->loseTargetTime = 3.4028235e+38f;
}

extern f32 g_gameClock[];
extern f32 g_unitRange[];

static inline f32 LimitToUnitRange(f32 g)
{
    f32* range = g_unitRange;
    f32 lo = range[0];
    f32 hi = range[1];
    f32 r;
    if (g < lo) {
        r = lo;
    } else if (hi < g) {
        r = hi;
    } else {
        r = g;
    }
    return r;
}

typedef int Quadword128 __attribute__((mode(TI)));
void *StoreFloatAsQuadword(u128* out, f32 f);
void* CopyQuadword(u128* out, void* src);
void* StoreQuadword(u128* out, u128 v);

// k times the vector at p, into dst (the quadword helpers' product).
static inline void StoreScaledQuadword(Vec4* dst, f32 k, u8* p)
{
    Quadword128 t;
    StoreFloatAsQuadword((u128*)&t, k);
    Quadword128 tv = t;
    Quadword128 u;
    CopyQuadword((u128*)&u, p);
    StoreQuadword((u128*)dst, ScaleQuadword(tv, u));
}
extern "C" f32 Arccosine(f32 x);
extern "C" void* CopyBytes(void* dst, const void* src, s32 n);
typedef void (*AgentMotionFn)(void* self, Agent* agent, s32 a, s32 b, Vec4* out, f32 t, f32 u);

// The agent's per-step motion: while following a clip's own motion it pushes along the clip's root
// motion; with a pitch it steers by the turn blend; during an arrival time it follows a Hermite
// curve; in state 16 it steers by the clip's progress; otherwise it takes the plain turning
// collider step.
void StepAgent(Agent* self, f32 dt)
{
    if (self->followsClipMotion != 0) {
        Vec4 motion;
        Vec4 v;
        AnimationPlayer* ap = self->statePlayer;
        PositionCurve* src = ap->anim->movedTrack->pos;
        (**(AgentMotionFn**)src)(src, self, 0, 0, &motion, ap->time, ap->speed);
        Vu0::Q(v) = Vu0::DivX(Vu0::Add(Vu0::Vec::Of(motion), Vu0::Vec::Of(self->headingVelocity)), Vu0::Vec::Scalar(dt)).q;
        Vu0::Q(v) = Vu0::RotateMembers(self->headingMatrix, Vu0::Q(v));
        AddColliderForce(self, &v);
        TurnColliderTowardRotation(self, g_gameClock[2], &self->headingMatrix, &self->turnGain);
    } else if (self->usesPitch != 0) {
        Vec4 v;
        Mat3 m2;
        Mat3 m;
        f32 a = __builtin_fabsf(Arccosine(Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->rot.r[0]), Vu0::Q(self->headingMatrix.r[0])))));
        f32 k = LimitToUnitRange(g_agentTurnBlendCoefficients.c[0] + a * (g_agentTurnBlendCoefficients.c[1] + a * g_agentTurnBlendCoefficients.c[2]));
        if (self->state == AGENT_STATE_CHASE) {
            f32 d = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->snappedGoal), Vu0::Q(self->v140))));
            f32* q = &self->fB30;
            k = k * LimitToUnitRange(q[0] + d * (q[1] + d * q[2]));
        }
        u128 s = Vu0::Scalar(-k);
        Vu0::Q(m.r[0]) = Vu0::MulX(Vu0::Q(self->m110.r[0]), s);
        Vu0::Q(m.r[1]) = Vu0::MulX(Vu0::Q(self->m110.r[1]), s);
        Vu0::Q(m.r[2]) = Vu0::MulX(Vu0::Q(self->m110.r[2]), s);
        CopyBytes(&m2, &m, 0x30);
        Vu0::Q(v) = Vu0::Rotate(m2, Vu0::Q(self->headingVelocity));
        SteerColliderTowardPosition(self, 0, 0, &v, (f32*)self->p210, dt);
        TurnColliderTowardRotation(self, g_gameClock[2], &self->headingMatrix, &self->turnGain);
    } else if (g_gameTime[0] < *(f32*)&self->arrivalTime) {
        Vec4 p;
        Vec4 w;
        Vec4 v;
        f32 left = *(f32*)&self->arrivalTime - g_gameTime[0];
        EvaluateHermiteVectorSegment(left, left <? dt, 1.0f, &self->pos, &self->v150, &self->hermiteEnd, &self->hermiteEndVelocity, &p, &w, 0);
        Vu0::Q(v) = Vu0::DivX(Vu0::Sub(Vu0::Q(w), Vu0::Q(self->v150)), Vu0::Scalar(dt));
        ClampVectorLength(&v, &v, 20000.0f);
        AddColliderForce(self, &v);
        TurnColliderTowardRotation(self, dt, &self->headingMatrix, &self->turnGain);
    } else if (self->state == AGENT_STATE_HURT && self->fA6C != 0) {
        Vec4 q2;
        Vec4 q;
        f32 x;
        AnimationPlayer* ap = self->statePlayer;
        if (ap != 0) {
            x = ap->time / ap->anim->length;
        } else {
            x = 1.0f;
        }
        f32 k = LimitToUnitRange(g_agentSteerBlendCoefficients.c[0] + x * (g_agentSteerBlendCoefficients.c[1] + x * g_agentSteerBlendCoefficients.c[2]));
        StoreScaledQuadword(&q, k, (u8*)&g_agentSteerRatesA);
        StoreScaledQuadword(&q2, k, (u8*)&g_agentSteerRatesB);
        SteerColliderTowardRotation(self, &self->headingMatrix, (f32*)&q, (Vec4*)&g_zeroVector, (f32*)&q2, dt);
        AddColliderForce(self, &self->gravity);
    } else {
        StepTurningCollider(self, dt);
    }
}

// The angle in radians, wrapped, from the agent's facing to the direction of its target (0 without
// one).
f32 ComputeAgentTargetBearing(Agent* self)
{
    PlacedObject* other = (PlacedObject*)self->desc08()->m62(self);
    if (other == 0) {
        return 0.0f;
    }
    Vec4 d;
    Vu0::Q(d) = Vu0::Sub(Vu0::Q(other->v140), Vu0::Q(self->v140));
    f32 a = ArctangentOfRatio(d.y, d.x);
    return WrapAngle(a - ArctangentOfRatio(self->m110.r[0].y, self->m110.r[0].x));
}


// Sets the agent's heading and pitch and rebuilds its heading matrix from them (yaw and pitch, or a
// turn about the up axis when it has no pitch), unless facing is blocked.
void SetAgentFacingAngles(Agent* self, f32 x, f32 y)
{
    if (IsAgentFacingBlocked(self) != 0) return;
    s32 t = self->usesPitch;
    self->heading = x;
    self->pitch = y;
    if (t != 0) {
        BuildYawPitchMatrix(x, y, &self->headingMatrix);
    } else {
        BuildAxisAngleMatrix((const Vec4*)&g_unitZVector, x, &self->headingMatrix);
    }
}


// Changes state until the guard's choice (slot 89, ChooseAgentState) equals the current state,
// unless the state is locked or forced or the Stun power-up is on (Player::stunActive).
void SettleAgentState(Agent* self)
{
    if (self->stateLocked != 0) return;
    if (self->stateForced != 0) return;
    if (g_player != 0 && g_player->stunActive != 0) return;
    for (;;) {
        s32 v = self->desc08()->m59(self);
        if (v == self->state) break;
        ChangeAgentState(self, v, 0);
    }
}

extern f32 g_frameDt;
void ComputeObjectSteeringHeading(f32 a, f32 b, PlacedObject* self, f32* p1, f32* p3, f32* out0, f32* out1, f32* out2);

// Turns the agent the way its animation moves it: takes the heading (and pitch) from the clip's
// motion, and scales the clip's speed by the ratio of the agent's real speed to the clip's so the
// two agree.
void FaceAgentFromAnimationMotion(Agent* self)
{
    f32 out[3];
    f32 zero = 0.0f;
    out[1] = zero;
    ComputeObjectSteeringHeading(g_frameDt, self->heading, self, 0, 0, &out[0], self->usesPitch ? &out[1] : 0, &out[2]);
    f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(self->headingVelocity)));
    if (0.0001f < out[2] && 0.0001f < len) {
        self->mainPlayer->speed *= len / out[2];
    }
    f32 y = out[1];
    SetAgentFacingAngles(self, out[0], y);
}

void ClearRootTries(PlacedObject* self);
extern f32 g_contactSideSigns[];
extern const Vec4 g_zeroVector;

struct AgentBody {
    u8 pad00[0x80];
    Vec4 v80;              // 0x80
};

struct AgentLinks {
    u8 pad00[0x50];
    s32 state;              // 0x50
    u8 pad54[0x58 - 0x54];
    s32 count;              // 0x58
    Agent* found[16];       // 0x5C
};

static inline void MulRotationInto(Agent* self, const Mat3& a, const Mat3& b)
{
    Mat3 r;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Q(x) = Vu0::RotateUntied(a, Vu0::Q(b.r[0]));
    r.r[0] = x;
    Vu0::Q(y) = Vu0::RotateUntied(a, Vu0::Q(b.r[1]));
    r.r[1] = y;
    Vu0::Q(z) = Vu0::RotateUntied(a, Vu0::Q(b.r[2]));
    r.r[2] = z;
    self->headingMatrix = r;
}

// The guard's per-frame update: the turning collider's, the secondary target and the decoy target
// (the player's contact owner while the squad is not alerted [inference: the Decoy power-up's
// decoy]). Then it applies pending changes, settles the state, takes the heading velocity from the
// state clip's root motion, runs the state methods, delivers its attack hits and, with
// alignsToFloor set, aligns to the floor.
void UpdateAgent(Agent* self, f32 dt)
{
    Vec4 push;
    Mat3 spin;
    Mat3 arc;
    s32 kind;
    UpdateTurningCollider(self, dt);
    if (self->repicksSecondaryTarget != 0) {
        PickAgentSecondaryTarget(self);
    }
    void* held = self->decoyTarget;
    if (held == 0) {
        if (((AgentLinks*)self->squad)->state != AGENT_SQUAD_STATE_ALERTED) {
            Player* target = (Player*)self->desc08()->m62(self);
            if (target != 0 && target == g_player) {
                if (target->contactOwner != 0 && IsObjectAttached((Collider*)target->contactOwner) != 0) {
                    SetAgentDecoyTarget(self, g_player->contactOwner);
                    if (self->desc08()->m57(self) == 0) {
                        SetAgentDecoyTarget(self, 0);
                    } else {
                        for (s32 i = 0; i < ((AgentLinks*)self->squad)->count; i++) {
                            if (((AgentLinks*)self->squad)->found[i] != self) {
                                SetAgentDecoyTarget(self, g_player->contactOwner);
                            }
                        }
                    }
                }
            }
        }
    } else if (IsObjectAttached((Collider*)held) == 0 || ((AgentLinks*)self->squad)->state != AGENT_SQUAD_STATE_ALERTED) {
        SetAgentDecoyTarget(self, 0);
    }
    if (self->loopBackArmed != 0 && FindColliderFloorContact(self, 0, 0) != 0) {
        ((void (*)(Agent*))((void**)self->desc)[100])(self);
    }
    ApplyPendingAgentChanges(self);
    SettleAgentState(self);
    AnimationPlayer* player = self->statePlayer;
    if (player != 0 && player->anim->movedTrack != 0) {
        PositionCurve* curve = player->anim->movedTrack->pos;
        if (curve != 0) {
            curve->vt->eval(curve, self, player->time, player->speed, 0, 0, &self->headingVelocity);
            u128 neg = Vu0::FromFloat(-1.0f);
            Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(self->headingVelocity), neg);
            Vu0::Q(push) = neg;
        } else {
            self->headingVelocity = g_zeroVector;
        }
    } else {
        self->headingVelocity = g_zeroVector;
    }
    self->desc08()->m5E(self, 0);
    ((void (*)(Agent*))self->desc08()->m5A)(self);
    if (self->squad != 0) {
        QueueAgentSquadUpdate((AgentSquad*)self->squad);
    }
    DeliverAgentAttackHits(self);
    if (self->alignsToFloor != 0) {
        AgentBody* floor = (AgentBody*)FindColliderFloorContact(self, 0, &kind);
        if (floor != 0) {
            Vec4 scale;
            u128 k = Vu0::FromFloatAt(g_contactSideSigns[kind]);
            Vu0::Q(push) = Vu0::MulX(Vu0::Q(floor->v80), k);
            Vu0::Q(scale) = k;
        } else {
            push = g_unitZVector;
        }
        BuildAxisAngleMatrix((const Vec4*)&g_unitZVector, self->heading, &spin);
        BuildShortestArcRotation(&g_unitZVector, &push, &arc);
        MulRotationInto(self, arc, spin);
    }
    ClearRootTries(self);
    self->usesStartPhase = 0;
}

extern f32 g_gameClock[];

// Chooses the guard's next state from its own, its squad's and the clock: a due taunt comes first;
// otherwise a calm squad sends it back to its patrol, a searching one to its search spot and an
// alerted one to notice the target and chase it, each after the guard's own delay. Gives back
// the current state when nothing changes.
s32 ChooseAgentState(Agent* self)
{
    s32 s = self->state;
    s32 m = GetAgentSquadState(self);

    if (self->tauntTime < g_gameClock[1]) {
        if (self->state != AGENT_STATE_DEFEATED && self->state != AGENT_STATE_HURT) {
            if (self->stateClips[AGENT_STATE_TAUNT].obj != 0) {
                s = AGENT_STATE_TAUNT;
                goto done;
            }
        }
    }

    switch (self->state) {
    case AGENT_STATE_DECIDE:
        switch (m) {
        case AGENT_SQUAD_STATE_SEARCHING:
            s = AGENT_STATE_GO_TO_SEARCH;
            break;
        case AGENT_SQUAD_STATE_CALM:
            s = AGENT_STATE_RETURN;
            break;
        case AGENT_SQUAD_STATE_ALERTED:
            s = AGENT_STATE_NOTICE;
            break;
        }
        break;
    case AGENT_STATE_PATROL:
        switch (m) {
        case AGENT_SQUAD_STATE_SEARCHING:
            if (self->alertReactTime < g_gameClock[1]) {
                s = AGENT_STATE_GO_TO_SEARCH;
            }
            break;
        case AGENT_SQUAD_STATE_CALM:
            if (self->mainPlayer != 0) {
                if ((self->flags & 0xC0000000) == 0x40000000) {
                    s = AGENT_STATE_IDLE;
                }
            } else {
                s = AGENT_STATE_IDLE;
            }
            break;
        case AGENT_SQUAD_STATE_ALERTED:
            if (self->alertReactTime < g_gameClock[1]) {
                s = AGENT_STATE_NOTICE;
            }
            break;
        }
        break;
    case AGENT_STATE_IDLE:
        switch (m) {
        case AGENT_SQUAD_STATE_SEARCHING:
            if (self->alertReactTime < g_gameClock[1]) {
                s = AGENT_STATE_GO_TO_SEARCH;
            }
            break;
        case AGENT_SQUAD_STATE_CALM:
            if (self->mainPlayer != 0) {
                if ((self->flags & 0xC0000000) == 0) {
                    s = AGENT_STATE_PATROL;
                }
            }
            break;
        case AGENT_SQUAD_STATE_ALERTED:
            if (self->alertReactTime < g_gameClock[1]) {
                s = AGENT_STATE_NOTICE;
            }
            break;
        }
        break;
    case AGENT_STATE_PATROL_ACTION:
        switch (m) {
        case AGENT_SQUAD_STATE_CALM:
            break;
        case AGENT_SQUAD_STATE_SEARCHING:
            if (self->alertReactTime < g_gameClock[1]) {
                s = AGENT_STATE_GO_TO_SEARCH;
            }
            break;
        case AGENT_SQUAD_STATE_ALERTED:
            if (self->alertReactTime < g_gameClock[1]) {
                s = AGENT_STATE_NOTICE;
            }
            break;
        }
        break;
    case AGENT_STATE_GO_TO_SEARCH:
        switch (m) {
        case AGENT_SQUAD_STATE_SEARCHING:
            if (HasAgentReachedPathEnd(self)) {
                s = AGENT_STATE_SEARCH;
            }
            break;
        case AGENT_SQUAD_STATE_CALM:
            s = AGENT_STATE_GIVE_UP_SEARCH;
            break;
        case AGENT_SQUAD_STATE_ALERTED:
            s = AGENT_STATE_NOTICE;
            break;
        }
        break;
    case AGENT_STATE_SEARCH:
        switch (m) {
        case AGENT_SQUAD_STATE_CALM:
            if (self->searchEndTime < g_gameClock[1]) {
                s = AGENT_STATE_GIVE_UP_SEARCH;
            }
            break;
        case AGENT_SQUAD_STATE_SEARCHING:
            if (self->pathValid == 0) {
                s = AGENT_STATE_GO_TO_SEARCH;
            }
            break;
        case AGENT_SQUAD_STATE_ALERTED:
            s = AGENT_STATE_NOTICE;
            break;
        }
        break;
    case AGENT_STATE_RETURN:
        switch (m) {
        case AGENT_SQUAD_STATE_CALM:
            if (HasAgentReachedPathEnd(self)) {
                s = AGENT_STATE_PATROL;
            }
            break;
        case AGENT_SQUAD_STATE_SEARCHING:
            if (self->alertReactTime < g_gameClock[1]) {
                s = AGENT_STATE_GO_TO_SEARCH;
            }
            break;
        case AGENT_SQUAD_STATE_ALERTED:
            if (self->alertReactTime < g_gameClock[1]) {
                s = AGENT_STATE_NOTICE;
            }
            break;
        }
        break;
    case AGENT_STATE_GIVE_UP_SEARCH:
        switch (m) {
        case AGENT_SQUAD_STATE_SEARCHING:
            s = AGENT_STATE_GO_TO_SEARCH;
            break;
        case AGENT_SQUAD_STATE_CALM:
            if (self->statePlayer == 0) {
                s = AGENT_STATE_RETURN;
            }
            break;
        case AGENT_SQUAD_STATE_ALERTED:
            if (self->alertReactTime < g_gameClock[1]) {
                s = AGENT_STATE_NOTICE;
            }
            break;
        }
        break;
    case AGENT_STATE_LOSE_TARGET:
    case AGENT_STATE_TAUNT:
    case AGENT_STATE_HURT:
        if (self->statePlayer == 0) {
            s = AGENT_STATE_DECIDE;
        }
        break;
    case AGENT_STATE_CHASE:
        if (m < 0) {
            break;
        }
        if (m < AGENT_SQUAD_STATE_ALERTED) {
            goto c83D0;
        } else if (m == AGENT_SQUAD_STATE_ALERTED) {
            if (self->statePlayer == 0) {
                s = AGENT_STATE_FACE_TARGET;
                break;
            } else {
                if (self->stateClips[AGENT_STATE_ATTACK].obj != 0) {
                    if (self->desc08()->m5D(self) != 0) {
                        s = AGENT_STATE_ATTACK;
                        break;
                    }
                }
                if (HasAgentReachedPathEnd(self) != 0) {
                    if (self->stateClips[AGENT_STATE_FACE_TARGET].obj != 0) {
                        s = AGENT_STATE_FACE_TARGET;
                    }
                }
            }
        }
        break;
    case AGENT_STATE_FACE_TARGET:
        if (m < 0) {
            break;
        }
        if (m < AGENT_SQUAD_STATE_ALERTED) {
            goto c83D0;
        } else if (m == AGENT_SQUAD_STATE_ALERTED) {
            if (self->stateClips[AGENT_STATE_ATTACK].obj != 0) {
                if (self->desc08()->m5D(self) != 0) {
                    s = AGENT_STATE_ATTACK;
                    break;
                }
            }
            if (self->pathValid == 0) {
                if (self->stateClips[AGENT_STATE_CHASE].obj != 0) {
                    s = AGENT_STATE_CHASE;
                }
            }
        }
        break;
    case AGENT_STATE_ATTACK:
        if (m < 0) {
            break;
        }
        if (m < AGENT_SQUAD_STATE_ALERTED) {
            goto c83D0;
        } else if (m == AGENT_SQUAD_STATE_ALERTED) {
            goto c7;
        }
        break;
c83D0:
        if (self->loseTargetTime < g_gameClock[1]) {
            s = AGENT_STATE_LOSE_TARGET;
        }
        break;
    case AGENT_STATE_NOTICE:
c7:
        if (self->statePlayer == 0) {
            s = AGENT_STATE_CHASE;
        }
        break;
    }
done:
    return s;
}


// Sets the point the agent heads for: snaps a copy to its path graph and takes it as the working
// goal unless a valid path exists and the new point is still near the old one.
void SetAgentGoalPoint(Agent* self, Vec4* p)
{
    Vec4 t;
    self->goalPoint = *p;
    t = self->goalPoint;
    if (self->pathGraph != 0) {
        SnapPointToOwnerGraph(self->pathGraph, &t, &t);
    }
    if (self->pathValid != 0) {
        u128 d = Vu0::Sub(Vu0::Q(self->snappedGoal), Vu0::Q(t));
        s32 far = g_agentGoalFarDistance < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
        if (far) {
            self->pathValid = 0;
        }
    }
    if (self->pathValid == 0) {
        self->snappedGoal = t;
    }
}

// True when the path is valid and the agent's path index has reached the number of points;
// ChooseAgentState tests it before leaving states 4, 5 and 12.
s32 HasAgentReachedPathEnd(Agent* self)
{
    s32 result = 0;
    if (self->pathValid != 0) {
        result = self->pathIndex == self->pathCount;
    }
    return result;
}


s32 IsObjectOfKind(BaseObject* list, s32 key);

// Filter of the agent's path search: refuses an object with flag bit 43 (unless it can be pushed)
// and one of kinds 5, 0x40 or 0x41, and accepts the rest.
s32 IsAgentPathBlocker(void* unused, Collider* self)
{
    if ((self->flags538 & (1ULL << 43)) != 0) {
        if ((self->desc->flags & 0x80) == 0)
            return 0;
        if (self->pushFactor == 0.0f)
            return 0;
    }
    if (IsObjectOfKind(self->root, 5) != 0 || IsObjectOfKind(self->root, 0x40) != 0 || IsObjectOfKind(self->root, 0x41) != 0)
        return 0;
    return 1;
}

void GatherCollidersInBox(World* world, Collider* skip, Vec4* a, Vec4* b, s32 (*filter)(void*, Collider*), void* arg, s32* count, Collider*** out);
Collider* FindNearestSpanObject(s32 flags, Vec4* a1, Vec4* a2, s32 count, Collider** list, ColliderSpan* out);

// Whether two points are within reach of each other in the ground plane (x and y).
static inline s32 IsNearPoint(Vu0::Vec a, Vu0::Vec b, f32 reach)
{
    return Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(a, b), Vu0::Sub(a, b)))) < reach;
}

// The game clock's time (its second word), read through the clock's address.
static inline f32 ClockTime(const f32* clock) { return clock[1]; }

// Builds the agent's path to its snapped goal point (not again within the retry delay of the last
// build). With fB90 set it makes a two-point path whose end is limited to fB94 from the agent and
// set on the floor below; otherwise it asks its path graph for up to 16 points, falling back to the
// straight two-point path. It resets pathIndex and stamps the time.
void BuildAgentPath(Agent* self)
{
    if (self->pathValid != 0) {
        if (!(g_agentPathRetryDelay[0] < ClockTime(g_gameClock) - self->pathBuiltTime)) return;
    }
    if (self->leapActive != 0) {
        self->pathCount = 2;
        u128 pos = Vu0::Q(self->v140);
        Vu0::Q(self->f940) = pos;
        f32 maxLen = __builtin_fabsf(self->leapSpan);
        u128 goal = Vu0::Q(self->snappedGoal);
        f32 len = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(goal, pos), Vu0::Sub(goal, pos))));
        Vec4 a;
        if (maxLen < len) {
            f32 t = maxLen / len;
            Vu0::Q(a) = Vu0::MulXSum(goal, Vu0::Scalar(t), pos, Vu0::Scalar(1.0f - t));
        } else {
            Vu0::Q(a) = goal;
        }
        Vec4 b;
        if (self->pathGraph != 0) {
            SnapPointToOwnerGraph(self->pathGraph, &a, &b);
        } else {
            b = a;
        }
        f32 reach = (maxLen <? len) * 0.5f;
        Vec4 c = b;
        while (IsNearPoint(Vu0::Vec::Of(c), Vu0::Vec::Of(self->v140), reach)) {
            f32 next = maxLen + 100.0f;
            maxLen = next <? len;
            f32 t = maxLen / len;
            Vu0::Q(c) = Vu0::MulXSum(Vu0::Q(self->snappedGoal), Vu0::Scalar(t), Vu0::Q(self->v140), Vu0::Scalar(1.0f - t));
            SnapPointToOwnerGraph(self->pathGraph, &c, &c);
        }
        PushBackMemoryMark();
        Vec4 d1;
        Vec4 d4;
        ColliderSpan span;
        s32 count;
        Collider** list;
        Vu0::Set(d1, Vu0::MulAddX(Vu0::Q(c), Vu0::Q(g_unitZVector), Vu0::Scalar(-500.0f)));
        Vu0::Set(d4, Vu0::MulAddX(Vu0::Q(c), Vu0::Q(g_unitZVector), Vu0::Scalar(500.0f)));
        GatherCollidersInBox(self->world, self, &d1, &d4, IsAgentPathBlocker, self, &count, &list);
        if (FindNearestSpanObject(1, &d4, &d1, count, list, &span) != 0) {
            f32 h = -((f32*)self->mesh.verts)[(self->probeIndex << 2) + 2] - 1.0f;
            if (self->contactsDisabled != 0) h += self->probeDepth;
            Vu0::Q(c) = Vu0::MulAddX(Vu0::Q(span.q[0]), Vu0::Q(g_unitZVector), Vu0::Scalar(h));
        }
        PopBackMemoryMark();
        self->f950 = c;
    } else {
        self->pathCount = 0;
        if (self->pathGraph != 0) {
            self->pathCount = FindOwnerGraphPath(self->pathGraph, &self->v140, &self->snappedGoal, 0x10, self->pathPoints);
        }
        if (self->pathCount == 0) {
            self->pathCount = 2;
            self->f940 = self->v140;
            self->f950 = self->snappedGoal;
        }
    }
    self->pathIndex = 0;
    self->pathValid = 1;
    self->pathBuiltTime = ClockTime(g_gameClock);
}

static inline f32 ClampTo(f32 v, const f32* r)
{
    f32 l = r[0];
    f32 h = r[1];
    f32 out;
    if (v < l)
        out = l;
    else if (h < v)
        out = h;
    else
        out = v;
    return out;
}

// Turns the agent along its path: skips the points it is already near, takes the direction to the
// next one (or the last segment's) as the yaw, and when it faces with a pitch (usesPitch) works the
// pitch out from the horizontal and vertical distance to the goal through two clamped curves.
void FaceAgentAlongPath(Agent* self)
{
    ((void (*)(Agent*))self->desc08()->m5F)(self);
    for (;;) {
        if (!(self->pathIndex < self->pathCount)) break;
        s32 i = self->pathIndex;
        u128 d = Vu0::Sub(Vu0::Q(self->v140), Vu0::Q(self->pathPoints[i]));
        s32 far = g_agentFacingFarDistance < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
        if (far) break;
        self->pathIndex = i + 1;
    }
    Vec4 dir;
    if (self->pathIndex < self->pathCount) {
        Vu0::Set(dir, Vu0::Sub(Vu0::Q(self->pathPoints[self->pathIndex]), Vu0::Q(self->v140)));
    } else {
        s32 m = self->pathCount;
        Vu0::Set(dir, Vu0::Sub(Vu0::Q(self->pathPoints[m - 1]), Vu0::Q(self->pathPoints[m - 2])));
    }
    f32 yaw;
    if (1.0f < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(dir), Vu0::Q(dir))))) {
        yaw = ArctangentOfRatio(dir.y, dir.x);
    } else {
        yaw = self->heading;
    }
    f32 pitch;
    if (self->usesPitch == 0) {
        pitch = 0.0f;
    } else {
        u128 e = Vu0::Sub(Vu0::Q(self->snappedGoal), Vu0::Q(self->v140));
        f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(e, e)));
        f32 dz = self->snappedGoal.z - self->v140.z;
        switch (self->state) {
        case AGENT_STATE_GO_TO_SEARCH: case AGENT_STATE_SEARCH: case AGENT_STATE_NOTICE: case AGENT_STATE_TAUNT:
        case AGENT_STATE_CHASE: case AGENT_STATE_FACE_TARGET: case AGENT_STATE_ATTACK: case 15:
            dz += *(f32*)self->fB20;
            break;
        }
        f32 g1 = g_agentPitchDistanceCoefficients.c[0] + dist * (g_agentPitchDistanceCoefficients.c[1] + dist * g_agentPitchDistanceCoefficients.c[2]);
        g1 = ClampTo(g1, g_agentPitchDistanceLimits.c);
        f32 adz = __builtin_fabsf(dz);
        f32 g2 = g_agentPitchHeightCoefficients.c[0] + adz * (g_agentPitchHeightCoefficients.c[1] + adz * g_agentPitchHeightCoefficients.c[2]);
        g2 = ClampTo(g2, g_agentPitchHeightLimits);
        pitch = g1 * g2 * g_agentPitchScale[0];
        if (dz < 0.0f) pitch = -pitch;
    }
    SetAgentFacingAngles(self, yaw, pitch);
}


// Turns the agent toward its goal point: heading and pitch from the direction to it.
void FaceAgentTowardGoalPoint(Agent* self)
{
    f32 x;
    f32 y;
    ConvertOffsetToSpherical(&self->goalPoint, &self->v140, &x, &y, 0);
    SetAgentFacingAngles(self, x, y);
}

void FindNearestAnimationPathTime(Animation* self, PlacedObject* owner, f32 start, Vec4* point, f32* outT, Vec4* outPos, Vec4* outDir);
BlendSourceEntry* FindEntryByObjectId(BlendAnimationView* self, BaseObject* key);

// Keeps the agent's goal point for its state: states 7, 10, 12, 13 and 14 aim at the position of
// its target (method 0x62), and on flag, state 4 aims at the nearest point on the main clip's path
// (or its own point when it has no clip) and state 5 at its place position.
void UpdateAgentGoal(Agent* self, s32 flag)
{
    Vec4 q;
    switch (self->state) {
    case AGENT_STATE_NOTICE:
    case AGENT_STATE_TAUNT:
    case AGENT_STATE_CHASE:
    case AGENT_STATE_FACE_TARGET:
    case AGENT_STATE_ATTACK: {
        PlacedObject* v = (PlacedObject*)self->desc08()->m62(self);
        if (v != 0) SetAgentGoalPoint(self, &v->v140);
        break;
    }
    case AGENT_STATE_RETURN:
        if (flag != 0) {
            if (self->mainClip != 0) {
                switch (self->resumeKind) {
                case 0:
                    FindNearestAnimationPathTime((Animation*)self->mainClip, self, self->savedClipTime, &self->v140, &self->resumeTime, &q, 0);
                    break;
                case 1: {
                    self->resumeTime = self->savedClipTime;
                    PoseSource* t = FindEntryByObjectId((BlendAnimationView*)self->mainClip, self)->mover;
                    t->vtbl[0](t, self, self->resumeTime, 1.0f, 0, &q, 0);
                    break;
                }
                }
                self->savedClipSpeed = 1.0f;
            } else {
                q = self->v190;
            }
            SetAgentGoalPoint(self, &q);
        }
        break;
    case AGENT_STATE_GO_TO_SEARCH:
        if (flag != 0) SetAgentGoalPoint(self, &self->searchSpot);
        break;
    }
}

// Writes 1 to *out when the path is valid and the agent is within the last two points, else 0.
void IsAgentNearPathEnd(Agent* self, s32* out) { if (self->pathValid && self->pathIndex >= self->pathCount - 2) { *out = 1; return; } *out = 0; }

void CreateAnimationPlayer(Animation* self, BaseObject* alt, s32 npairs, TargetBinding* pairs, s32 flags, AnimationPlayer** out, f32 fa, f32 fb);
void AddAnimationPlayerRecordCallback(AnimationPlayer* a0, PlacedObject** a1);
Attachment* FindPlayerAttachmentByOwner(AnimationPlayer* a0, s32 owner);

// Creates the agent's main animation player from its state object's clip, binds it to the object
// and puts the agent's own position and orientation attachments, when it has them, into mode 5.
void CreateAgentAnimationPlayer(Agent* self)
{
    StateResetObject* sub = ((StateResetObject*)self->stateObject);
    if (sub->id2DC != 0) {
        s32 pair[2];
        pair[0] = sub->id;
        pair[1] = (s32)self;
        CreateAnimationPlayer((Animation*)sub->id2DC, self, 1, (TargetBinding*)pair, 1, &self->mainPlayer, 0.0f, 1.0f);
        AddAnimationPlayerRecordCallback(self->mainPlayer, (PlacedObject**)((self->stateObject)));
        Attachment* node = FindPlayerAttachmentByOwner(self->mainPlayer, GetEffectiveObjectId(self));
        if ((void*)node == self->positionAttachment) {
            node->mode0 = 5;
        }
        if ((void*)node == self->orientationAttachment) {
            node->mode1 = 5;
        }
    }
}

extern f32 g_frameDt;
s32 HasAnimationDrivenAttachment(SwitchedCollider *self);
void ComputeObjectSteeringHeading(f32 a, f32 b, PlacedObject* self, f32* p1, f32* p3, f32* out0, f32* out1, f32* out2);

// The per-frame facing of the agent by state: states 1 and 2 take it from the animation's motion
// when an attachment drives it, state 3 from the animation's steering heading, states 4, 5 and 12
// face along the path and states 7, 10, 13 and 14 face the goal point.
void UpdateAgentState(Agent* self)
{
    self->desc08()->m62(self);
    switch (self->state) {
    case AGENT_STATE_DECIDE:
    case AGENT_STATE_HURT:
        break;
    case AGENT_STATE_PATROL:
    case AGENT_STATE_IDLE:
        if (HasAnimationDrivenAttachment(self) != 0)
            FaceAgentFromAnimationMotion(self);
        break;
    case AGENT_STATE_PATROL_ACTION:
        if (self->mainPlayer != 0) {
            f32 out[3];
            f32 zero = 0.0f;
            out[1] = zero;
            ComputeObjectSteeringHeading(g_frameDt, self->heading, self, 0, 0, &out[0], self->usesPitch ? &out[1] : 0, &out[2]);
            f32 y = out[1];
            SetAgentFacingAngles(self, out[0], y);
        }
        ScheduleItemTimeouts((StateResetGroup*)(((StateResetObject*)self->stateObject)->group));
        break;
    case AGENT_STATE_RETURN:
    case AGENT_STATE_GO_TO_SEARCH:
    case AGENT_STATE_CHASE:
        FaceAgentAlongPath(self);
        break;
    case AGENT_STATE_NOTICE:
    case AGENT_STATE_TAUNT:
    case AGENT_STATE_FACE_TARGET:
    case AGENT_STATE_ATTACK:
        FaceAgentTowardGoalPoint(self);
        break;
    }
}

// What a state change tells the script (event 15): the old state and where the new one is.
struct StateChangeArgs { s32* oldSlot; s32* stateSlot; };
extern f32 g_gameClock[];

// Moves the agent to a new state: clears the change-request bit, calls the leave and enter slots
// (0x5B, 0x5C) around storing the state and its game clock time, and raises script event 15 with
// the old and new state.
void ChangeAgentState(Agent* self, s32 state, void* context)
{
    self->requestBits &= -2;
    if (self->state == state) return;
    s32 old = self->state;
    self->desc08()->m5B(self, state, context);
    self->state = state;
    self->stateTime = g_gameClock[1];
    self->desc08()->m5C(self, old, context);
    StateChangeArgs frame;
    frame.oldSlot = &old;
    frame.stateSlot = &self->state;
    TriggerScriptEvent(self, 15, 2, &frame);
}


// Forces a state: mode -1 releases the forced flag, any other mode sets it and changes to that
// state.
void ForceAgentState(Agent* self, s32 mode, void* value)
{
    if (mode == -1) {
        self->stateForced = 0;
    } else {
        self->stateForced = 1;
        ChangeAgentState(self, mode, value);
    }
}

void StopAnimationPlayer(AnimationPlayer* self);

// Cleans up when the agent leaves its state: remembers the clip's phase, clears the clip-motion,
// facing, state-lock and loop-back flags and runs method 3 on the mesh key objects. Per state it
// then stops the main player (1), hands the state object back (3), sets the retarget time (14),
// re-enables contacts (11, 16) or clears a deadline (8). The state player is stopped last.
void LeaveAgentState(Agent* self, s32 mode)
{
    s32 i;
    if (self->statePlayer != 0) {
        self->lastClipPhase = self->statePlayer->time / self->statePlayer->anim->length;
    }
    self->followsClipMotion = 0;
    self->facingLocked = 0;
    self->stateLocked = 0;
    self->loopBackArmed = 0;
    for (i = 0; i < self->attackPartCount; i++) {
        ((BaseObject*)self->attackParts[i].obj)->desc->m03((BaseObject*)self->attackParts[i].obj);
    }
    switch (self->state) {
    case AGENT_STATE_PATROL:
        if (self->mainPlayer != 0 && mode != 2) {
            self->savedClipTime = self->mainPlayer->time;
            self->savedClipSpeed = self->mainPlayer->speed;
            StopAnimationPlayer(self->mainPlayer);
            self->mainPlayer = 0;
        }
        break;
    case AGENT_STATE_PATROL_ACTION:
        if (self->mainPlayer != 0) {
            StopAnimationPlayer(self->mainPlayer);
            self->mainPlayer = 0;
        }
        ((StateResetObject*)self->stateObject)->desc->m18(((StateResetObject*)self->stateObject), self);
        SetStateAndNotify(((StateResetObject*)self->stateObject), 0);
        self->stateObject = 0;
        if (mode == 1) {
            self->resumeTime = self->savedClipTime;
        }
        break;
    case AGENT_STATE_ATTACK:
        self->nextAttackTime = g_gameTime[0] + RandomFloatInRange(self->attackCooldownMin, self->attackCooldownMax);
        break;
    case AGENT_STATE_DEFEATED:
        self->state = mode;
        InitContactPairFlags(g_currentWorld, self);
    case AGENT_STATE_HURT:
        self->contactsDisabled = 0;
        break;
    case AGENT_STATE_LOSE_TARGET:
        self->loseTargetTime = 3.4028235e+38f;
        break;
    }
    if (self->statePlayer != 0) {
        StopAnimationPlayer(self->statePlayer);
        self->statePlayer = 0;
        self->requestBits &= ~2;
    }
}



void SetAnimationPlayerSpeed(AnimationPlayer* t, f32 x);
struct ScatterController;
void CreateAnimationPlayerWithoutPresetTargets(Animation* self, BaseObject* alt, f32 fa, f32 fb, s32 flags, AnimationPlayer** out);
void CreateAnimationPlayer(Animation* self, BaseObject* alt, s32 npairs, TargetBinding* pairs, s32 flags, AnimationPlayer** out, f32 fa, f32 fb);
Attachment* FindPlayerAttachmentByOwner(AnimationPlayer* a0, s32 owner);
void TransformPointBetweenFrames(PlacedObject* from, PlacedObject* to, Vec4* in, Vec4* out);
void GatherAnimationEventObjects(Animation* self, BaseObject* ctx, s32* outCount, BaseObject*** outArr);
void FadeOutPlacedObject(Collider* self, f32 time);

extern u8 g_flagTable[];
extern u8 g_scatterController[];

// Set-up on entering the agent's new state: follows the state's secondary clip as the mesh, does
// the per-state work (a main player in state 1, the scatter, flag bit, fade-out and contact change
// in state 11, one hit used up in state 16, deadlines reset in 6, 7 and 10), then starts the
// state's clip on the state player at the remembered phase and faces along the path or at the goal.
void EnterAgentState(Agent* self, s32 evt, Animation* arg)
{
    Animation* tgt;
    Animation* t;

    if (arg != 0) {
        tgt = arg;
    } else {
        tgt = (Animation*)self->stateClips[self->state].obj;
    }
    t = (Animation*)self->secondaryClips[self->state].obj;
    if (t == 0) {
        t = ((Animation*)self->defaultSecondaryClip);
    }
    SetTurningColliderFollowedMesh(self, (Collider*)t, 0);
    self->desc08()->m5E(self, 1);

    switch (self->state) {
    case AGENT_STATE_IDLE:
        if (self->mainPlayer != 0) {
            SetAnimationPlayerSpeed(self->mainPlayer, 1.0f);
        } else {
            SetAgentFacingAngles(self, self->v1D0.z, 0.0f);
        }
        break;
    case AGENT_STATE_PATROL_ACTION:
        if (((StateResetObject*)self->stateObject)->id2D0 == 2) {
            CreateAgentAnimationPlayer(self);
        }
        break;
    case AGENT_STATE_PATROL:
        if (((Animation*)self->mainClip) != 0 && evt != 2) {
            Attachment* v;
            CreateAnimationPlayerWithoutPresetTargets(((Animation*)self->mainClip), self, self->resumeTime, self->savedClipSpeed, 1, &self->mainPlayer);
            v = FindPlayerAttachmentByOwner(self->mainPlayer, GetEffectiveObjectId(self));
            if ((void*)v == self->positionAttachment) {
                v->mode0 = 5;
            }
            if ((void*)v == self->orientationAttachment) {
                v->mode1 = 5;
            }
        }
        break;
    case AGENT_STATE_DEFEATED: {
        Quad4 vec;
        s32 count;
        BaseObject** list;
        TransformPointBetweenFrames(self, 0, (Vec4*)self->coinDropOffset, (Vec4*)&vec);
        ScatterObjectsAtPoint((ScatterController*)g_scatterController, &vec, self->coinDropCount, self->coinDropKeepsCountdowns);
        InitContactPairFlags(g_currentWorld, self);
        if (((Animation*)self->mainClip) != 0) {
            s32 i;
            PushBackMemoryMark();
            i = 0;
            GatherAnimationEventObjects(((Animation*)self->mainClip), self, &count, &list);
            while (i < count) {
                BaseObject* e = list[i++];
                RemoveFromSmallList((StateResetGroup*)((StateResetObject*)e)->group, (StateResetObject*)e);
            }
            PopBackMemoryMark();
        }
        SetFlagTableBit((FlagTable*)g_flagTable, self->defeatedFlagIndex);
        if (((BaseObject*)self->target) != 0) {
            ((BaseObject*)self->target)->desc->m18(((BaseObject*)self->target), self);
            self->target = 0;
        }
        if (self->fadesOut != 0) {
            f32 f = self->fadeDelay;
            if (tgt != 0) {
                f += tgt->length;
            }
            FadeOutPlacedObject(self, f);
        }
        self->contactsDisabled = 1;
        break;
    }
    case AGENT_STATE_HURT:
        self->contactsDisabled = 1;
        self->hitsLeft--;
        break;
    case AGENT_STATE_SEARCH:
        self->searchEndTime = 3.4028235e+38f;
        SetAgentFacingAngles(self, self->searchHeading, 0.0f);
        break;
    case AGENT_STATE_NOTICE:
        self->alertReactTime = 3.4028235e+38f;
        break;
    case AGENT_STATE_TAUNT:
        self->tauntTime = 3.4028235e+38f;
        break;
    }

    if (tgt != 0) {
        f32 w;
        s32 mode;
        if (self->state == AGENT_STATE_IDLE && self->usesStartPhase != 0) {
            f32 t = self->startPhase;
            w = (0.0f <= t) ? t : RandomFloatInRange(0.0f, 1.0f);
        } else {
            Animation* cur = ((Animation*)self->lastClip);
            if (cur == 0) {
                w = 0.0f;
            } else if (tgt == cur) {
                w = self->lastClipPhase;
            } else {
                s32 i;
                w = 0.0f;
                for (i = 0; i < self->clipGroupCount; i++) {
                    AgentClipGroup* g = &self->clipGroups[i];
                    u32 j;
                    for (j = 0; j < 4; j++) {
                        if (((BaseObject*)self->lastClip)->id == g->ids[j]) {
                            break;
                        }
                    }
                    if (j < 4) {
                        for (j = 0; j < 4; j++) {
                            if (((BaseObject*)tgt)->id == g->ids[j]) {
                                break;
                            }
                        }
                        if (j < 4) {
                            w = self->lastClipPhase;
                            break;
                        }
                    }
                }
            }
        }
        mode = (w != 0.0f) ? 3 : 1;
        if ((evt ^ 0xB) == 0) {
            mode |= 4;
        }
        if (self->bindingKey == -1 || self->bindingObject == 0) {
            CreateAnimationPlayerWithoutPresetTargets(tgt, self, w * tgt->length, 1.0f, mode, &self->statePlayer);
        } else {
            CreateAnimationPlayer(tgt, self, 1, (TargetBinding*)&self->bindingKey, mode, &self->statePlayer, w * tgt->length, 1.0f);
        }
        self->lastClip = tgt;
        self->lastClipPhase = 0.0f;
    }

    switch (self->state) {
    case AGENT_STATE_PATROL:
    case AGENT_STATE_RETURN:
    case AGENT_STATE_GO_TO_SEARCH:
    case AGENT_STATE_CHASE:
        FaceAgentAlongPath(self);
        break;
    case AGENT_STATE_NOTICE:
    case AGENT_STATE_TAUNT:
    case AGENT_STATE_FACE_TARGET:
    case AGENT_STATE_ATTACK:
        FaceAgentTowardGoalPoint(self);
        break;
    }
}

// The state of the agent's keeper (3 when it has none).
s32 GetAgentSquadState(Agent* self) { if (!self->squad) return AGENT_SQUAD_STATE_EMPTY; return ((AgentSquad*)self->squad)->state; }

#include "object_message.h"
struct TrackedNodeOffer;

struct AgentHit {
    PlacedObject* obj;      // 0x00: what was hit
    u8 pad04[0x0C - 0x04];
    s32 flags;              // 0x0C
    s32 mask;               // 0x10
    u8 pad14[0x28 - 0x14];
    f32 height;             // 0x28
    u8 pad2C[0x30 - 0x2C];
    Vec4 push;             // 0x30
};

struct AgentNotice {
    Agent* self;
    PlacedObject* obj;
};

struct ObjectEvent;
extern const Vec4 g_unitXVector;

// The agent's reaction to a hit on an object: ignored while requests are blocked or the object is
// in the target pool; otherwise the generic handler runs. When the hit counts, the agent turns away
// from the push, changes to state 16 (if it has hits left) or 11, tells its member group the hit
// point and direction and sends itself notification 0x17.
s32 HandleAgentObjectEvent(Agent* self, AgentHit* ev)
{
    SlotMessage msg;
    if (self->requestsBlocked != 0) {
        return 1;
    }
    if (self->projectilePool != 0 && (ev->obj->desc->flags & 2) != 0 && IsObjectInPool((ObjectPool*)self->projectilePool, (Collider*)ev->obj) != 0) {
        return 1;
    }
    s32 handled = HandleObjectEvent(self, (ObjectEvent*)ev);
    if (handled == 0 || (ev->flags & 0x20) == 0) {
        return handled;
    }
    void* key = 0;
    s32 i = self->extraClipCount;
    while (--i >= 0) {
        PendingAgentEntry* r = &self->extraClips[i];
        if (r->mask & ev->mask) {
            key = r->obj;
            break;
        }
    }
    if (self->turnsToPush != 0) {
        if (0.0001f < Vu0::ToFloat(Vu0::Length(Vu0::Q(ev->push)))) {
            self->facingLocked = 0;
            f32 heading = ArctangentOfRatio(-ev->push.y, -ev->push.x);
            f32 turn = WrapAngle(heading - self->heading);
            SetAgentFacingAngles(self, WrapAngle(self->heading + turn * *(f32*)&self->fBD0), self->pitch);
            TurnColliderTowardHeading(self);
        }
    }
    ChangeAgentState(self, self->hitsLeft > 0 ? 16 : 11, key);
    if (self->memberGroup != 0) {
        msg.kind = 6;
        Vu0::Q(msg.vb) = Vu0::Q(self->v140);
        msg.vb.z = ev->height;
        if (ev->obj != 0 && (ev->obj->desc->flags & 1) != 0) {
            Vu0::Q(msg.va) = Vu0::DivX(Vu0::Sub(Vu0::Q(self->v140), Vu0::Q(ev->obj->v140)), Vu0::Length(Vu0::Sub(Vu0::Q(self->v140), Vu0::Q(ev->obj->v140))));
        } else {
            Vu0::Set(msg.va, Vu0::NormalizeOrMoved(Vu0::Q(ev->push), Vu0::Q(g_unitXVector)));
        }
        self->memberGroup->desc->m1B(self->memberGroup, &msg);
    }
    ((AgentNotice*)&msg)->self = self;
    ((AgentNotice*)&msg)->obj = ev->obj;
    self->desc->m0E(self, 0x17, &msg);
    return handled;
}

// What slot 76 is asked about: a kind and the object concerned.
#include "agent_request.h"

extern "C" void* FillMemory(void* p, s32 value, s32 size);
PlacedObject* FindNodeForQuery(NodeQuery* q, s32 n, PlacedObject** list);

// Slot 76 of the agent: refuses (0) when slot 75 refuses the kind; otherwise builds a node query
// from the request (its object, kind and the agent's position) and returns whether a node accepts
// it.
s32 ApplyHitToAgent(Agent* self, AgentRequest* req)
{
    NodeQuery f;

    if (self->desc05()->m4B(self, req->kind00) != 0) return 0;
    FillMemory(&f, 0, 0x40);
    f.p00 = req->ref04;
    f.hold = self;
    if (req->kind00 == HIT_KIND_SINK) {
        f.kind = req->kind00;
    } else if (f.p00 == 0) {
        f.kind = 2;
    } else if (((BaseObject*)f.p00)->desc->flags & 0x20) {
        f.kind = 0x10;
    } else {
        f.kind = 2;
    }
    f.pos = self->v140;
    return FindNodeForQuery(&f, 0, 0) != 0;
}

// Slot 75 of the agent: true while the agent's requests are blocked.
s32 IsAgentImmuneToHit(Agent* self, s32 unused1) { return self->requestsBlocked != 0; }



void StopAnimationPlayer(AnimationPlayer* self);

// Acts on the agent's request bits: bit 1 ends the state player (once defeated it parks it at its
// end instead), bit 0 changes to the requested state.
void ApplyPendingAgentChanges(Agent* self) {
    if (self->requestBits == 0) {
        return;
    }
    if (self->requestBits & 2) {
        if (self->statePlayer != 0) {
            if (self->state != AGENT_STATE_DEFEATED) {
                StopAnimationPlayer(self->statePlayer);
                self->statePlayer = 0;
            } else {
                self->statePlayer->time = self->statePlayer->anim->length;
                self->statePlayer->delay = 3.4028235e+38f;
            }
        }
        s32 m = -3;
        self->requestBits &= m;
    }
    if (self->requestBits & 1) {

        ChangeAgentState(self, self->requestedState, 0);
    }
}

struct ValueRange;

// Starts a leap to the next path point (or the last): works out the flight time from the distance
// (clamped through the range at +0xB9C, times fB98) and the launch velocity that lands there under
// gravity, sets the arrival time, faces the direction of travel (reversed when fB94 is negative)
// and keeps the end and velocity as the Hermite curve StepAgent follows.
void SteerAgentAlongPath(Agent* self)
{
    s32 last = self->pathCount - 1;
    s32 n = self->pathIndex;
    n = (n < last) ? n : last;
    Vec4 target;
    Vu0::Q(target) = Vu0::Q(self->pathPoints[n]);
    Vec4 d;
    Vu0::Q(d) = Vu0::Sub(Vu0::Q(target), Vu0::Q(self->v140));
    f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(d), Vu0::Q(d))));
    f32 t = ClampToRange((ValueRange*)&self->leapFractionRange, dist / __builtin_fabsf(self->leapSpan));
    f32 time = t * self->leapDuration;
    Vec4 vel;
    Vu0::Q(vel) = Vu0::MulXSum(Vu0::Q(d), Vu0::Scalar(1.0f / time), Vu0::Q(self->gravity), Vu0::Scalar(time * -0.5f));
    self->desc02()->m20(self, &vel);
    *(f32*)&self->arrivalTime = g_gameTime[0] + time;
    f32 speed = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(d), Vu0::Q(d))));
    self->hermiteEnd = target;
    u128 pos = Vu0::MulAddX(Vu0::Q(vel), Vu0::Q(self->gravity), Vu0::Scalar(time));
    Vu0::Q(self->hermiteEndVelocity) = pos;
    if (1.0f < speed) {
        f32 ang = ArctangentOfRatio(d.y, d.x);
        if (self->leapSpan < 0.0f) ang += 3.14159265f;
        SetAgentFacingAngles(self, ang, 0.0f);
        Vec4 w;
        u128 s = Vu0::FromFloat(-1.0f);
        u128 r = Vu0::RotateTransposed(self->headingMatrix, Vu0::MulX(Vu0::Q(vel), s));
        Vu0::Q(w) = s;
        Vu0::Q(self->headingVelocity) = r;
    } else {
        self->headingVelocity = g_zeroVector;
    }
}

f32 GetAnimationMarkerTime(Animation* self, s32 key);
void SeekAnimationPlayer(AnimationPlayer* self, s32 mode, f32 a, f32 b);

// Slot 96 of the agent: clears the loop-back arming, the path flag and arrival time, and seeks the
// state player to the marker 0x1B1 of its clip.
void RestartAgentClip(Agent* self)
{
    self->loopBackArmed = 0;
    self->pathValid = 0;
    f32 r = GetAnimationMarkerTime(self->statePlayer->anim, 0x1B1);
    SeekAnimationPlayer(self->statePlayer, 0, r, 1.0f);
    self->arrivalTime = 0;
}


// True when a contact with other counts for the agent's target: only for the target itself, never
// in states 10, 11 and 16, always in 12 to 14, else for objects under its own root or in the target
// set.
s32 TestAgentTargetContact(Agent* self, s32 key, Collider* other)
{
    if (key != (s32)self->target)
        return 0;
    switch (self->state) {
    case AGENT_STATE_TAUNT:
    case AGENT_STATE_DEFEATED:
    case AGENT_STATE_HURT:
        goto ret0;
    case AGENT_STATE_CHASE:
    case AGENT_STATE_FACE_TARGET:
    case AGENT_STATE_ATTACK:
        goto ret1;
    }
    if (!other)
        goto ret0;
    if (other->root == self->root)
        goto ret1;
    if (!self->projectilePool)
        goto ret0;
    if (!IsObjectInPool((ObjectPool*)self->projectilePool, other))
        goto ret0;
ret1:
    return 1;
ret0:
    return 0;
}

// What HandleAgentNotification is handed with a notification: the sender first, then a time or
// an object, then an event code.
struct AgentNotification {
    void* source;           // 0x00
    union {
        f32 time;           // 0x04
        void* obj;          // 0x04
    };
    s32 code;               // 0x08
};

AnimEvent* FindAnimationMarkerEvent(Animation* self, s32 key);
typedef void (*AgentSlotFn)(Agent* self);

// The agent's message handler, after the switched collider's: kind 5 (an animation player ended)
// ends the state clip or clears the main clip, 0x15 and 0x16 take a state object in and out of
// state 3, 0x13 is an animation marker (codes set the motion, path, facing, lock and block flags),
// and 0xA and 0x17 set the retarget deadline by how many agents are nearer.
void HandleAgentNotification(Agent* self, s32 kind, AgentNotification* msg)
{
    HandleSwitchedColliderNotification(self, kind, msg);
    switch (kind) {
    case 5:
        if ((void*)msg == self->statePlayer) {
            self->requestBits |= 2;
        } else if ((void*)msg == self->mainPlayer) {
            SetAgentMainClip(self, 0);
        }
        break;
    case 0x15: {
        if (msg->source != self->mainPlayer) {
            break;
        }
        StateResetObject* obj = (StateResetObject*)msg->obj;
        self->stateObject = obj;
        obj->desc->m17(obj, self);
        self->requestBits |= 1;
        self->requestedState = AGENT_STATE_PATROL_ACTION;
        s32 state;
        s32 id = ((StateResetObject*)self->stateObject)->id2E0;
        AgentSquad* keeper;
        if (id != -1 && (keeper = (AgentSquad*)self->squad) != 0) {
            if (keeper->selectedId == -1) {
                keeper->selectedId = id;
            }
            state = ((AgentSquad*)self->squad)->selectedId == ((StateResetObject*)self->stateObject)->id2E0 ? 1 : 2;
        } else {
            state = 2;
        }
        SetStateAndNotify((StateResetObject*)self->stateObject, state);
        break;
    }
    case 0x16:
        if (msg->source != self->stateObject) {
            break;
        }
        switch (msg->code) {
        case 2:
            if (self->state == AGENT_STATE_PATROL_ACTION) {
                CreateAgentAnimationPlayer(self);
            }
            break;
        case 0:
            self->requestedState = AGENT_STATE_PATROL;
            self->requestBits |= 1;
            break;
        }
        break;
    case 0x13: {
        AnimationPlayer* player = (AnimationPlayer*)msg->source;
        Animation* anim = player->anim;
        if (player != self->statePlayer) {
            break;
        }
        switch (msg->code) {
        case 0x138:
            if (anim->movedTrack == 0) {
                break;
            }
        slope: {
            Vec4 v;
            Vec4 w;
            PositionCurve* c = anim->movedTrack->pos;
            c->vt->eval(c, self, msg->time, player->speed, 0, 0, &v);
            u128 s = Vu0::FromFloat(-1.0f);
            Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(v), s);
            Vu0::Q(v) = Vu0::Rotate(self->headingMatrix, Vu0::Q(v));
            Vu0::Q(w) = s;
            self->desc02()->m20(self, &v);
            break;
        }
        case 0x1A6:
            if (FindAnimationMarkerEvent(anim, 0x1A7) == 0) {
                break;
            }
            if (anim->movedTrack == 0 || anim->movedTrack->pos == 0) {
                break;
            }
            self->followsClipMotion = 1;
            goto slope;
        case 0x1A7:
            self->followsClipMotion = 0;
            break;
        case 0x1AC: {
            self->leapActive = 1;
            self->pathValid = 0;
            AnimEvent* from = FindAnimationMarkerEvent(anim, 0x1AE);
            AnimEvent* mid = FindAnimationMarkerEvent(anim, 0x1AF);
            AnimEvent* to = FindAnimationMarkerEvent(anim, 0x1B1);
            AnimEvent* alt = FindAnimationMarkerEvent(anim, 0x1B0);
            if (from == 0 || to == 0 || mid == 0) {
                break;
            }
            // The end marker in a variable of its own: local-alloc gives it s0 in this block,
            // which keeps the animation out of s0 (docs/TOOLCHAIN.md, global-alloc).
            AnimEvent* end = alt != 0 ? alt : to;
            Vec4 p0;
            Vec4 p1;
            f32 zero = 0.0f;
            anim->movedTrack->pos->vt->eval(anim->movedTrack->pos, self, from->a0.f, zero, 0, &p0, 0);
            anim->movedTrack->pos->vt->eval(anim->movedTrack->pos, self, end->a0.f, zero, 0, &p1, 0);
            self->leapSpan = p1.x - p0.x;
            self->leapDuration = (end->a0.f - from->a0.f) / anim->speedScale;
            break;
        }
        case 0x1AD:
            self->leapActive = 0;
            break;
        case 0x1AE:
            ((AgentSlotFn)self->desc08()->m61)(self);
            break;
        case 0x1AF:
            self->loopBackArmed = 1;
            break;
        case 0x1B1:
            if (self->loopBackArmed != 0) {
                AnimEvent* e = FindAnimationMarkerEvent(anim, 0x1B0);
                f32 t = e != 0 ? e->a0.f : msg->time;
                SeekAnimationPlayer(self->statePlayer, 0, t, e != 0 ? 1.0f : 0.0f);
            }
            break;
        case 0x1AA:
            self->stateLocked = 1;
            break;
        case 0x1AB:
            self->stateLocked = 0;
            break;
        case 0x1A8:
            self->facingLocked = 1;
            break;
        case 0x1A9:
            self->facingLocked = 0;
            break;
        case 0x1B2:
            self->requestsBlocked = 1;
            break;
        case 0x1B3:
            self->requestsBlocked = 0;
            break;
        case 0x1A5: {
            ObjectPool* g = (ObjectPool*)self->projectilePool;
            if (g != 0) {
                if (g->id50 == -1) {
                    g->fE0 = self->desc08()->m62(self);
                }
                LaunchChosenPoolObject((ObjectPool*)self->projectilePool, 1);
            }
            break;
        }
        }
        break;
    }
    case 0xA:
        if (msg->obj == self && self->loopBackArmed != 0) {
            ((AgentSlotFn)self->desc08()->m60)(self);
        }
        break;
    case 0x17: {
        Collider* mine = (((Collider*)msg->source)->desc->flags & 2) ? (Collider*)msg->source : 0;
        Collider* other = (((Collider*)msg->obj)->desc->flags & 2) ? (Collider*)msg->obj : 0;
        if (TestAgentTargetContact(self, (s32)mine, other) == 0) {
            break;
        }
        Collider* found[32];
        f32 dist = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->v140), Vu0::Q(mine->v140))));
        s32 count = 0;
        s32 nearer = 0;
        s32 n = GatherObjectsById(self->world, 5, 8, 0, 0x20, found);
        for (s32 i = 0; i < n; i++) {
            Agent* o = (Agent*)found[i];
            if (o == self) {
                continue;
            }
            if (TestAgentTargetContact(o, (s32)mine, other) == 0) {
                continue;
            }
            count++;
            s32 closer = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(o->v140), Vu0::Q(mine->v140)))) < dist;
            nearer += closer;
        }
        if (nearer == 0) {
            self->tauntTime = g_gameClock[1] + *(f32*)&self->tauntDelayMin;
        } else {
            f32 r = RandomFloatInRange((f32)(nearer - 1) / (f32)count, (f32)nearer / (f32)count);
            self->tauntTime = g_gameClock[1] + (1.0f - r) * *(f32*)&self->tauntDelayMin + r * self->tauntDelayMax;
        }
        break;
    }
    }
}

// Slot 0x170 of the agent: always 2, the answer AreAgentSquadMembersDoneSearching takes as an immediate yes.
s32 AnswerAgentSearchPoll(void)
{
    return 2;
}

extern f32 g_unitRange[];

static inline f32 Limit(f32 g, f32 lo, f32 hi)
{
    if (g < lo) return lo;
    if (hi < g) return hi;
    return g;
}

// Whether the agent may take its target now: it has a target, which is not refusing (method 0x4D
// for objects of flag 8), its distance is inside the target range, its bearing (scaled by a curve
// of the distance) is within targetAngleLimit, the retarget time has passed and the target pool, if
// any, has an object to choose.
s32 CanAgentAttackTarget(Agent* self)
{
    SwitchedCollider* target = (SwitchedCollider*)self->desc08()->m62(self);
    if (target == 0) {
        return 0;
    }
    if ((target->desc->flags & 8) != 0) {
        if (target->desc05()->m4D(target) != 0) {
            return 0;
        }
    }
    f32 dist = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->v140), Vu0::Q(target->v140))));
    if (IsInsideRange((ValueRange*)&self->attackRangeMin, dist) == 0) {
        return 0;
    }
    f32 bearing = __builtin_fabsf(ComputeAgentTargetBearing(self));
    f32 g = g_agentTargetRangeCoefficients.c[0] + dist * (g_agentTargetRangeCoefficients.c[1] + dist * g_agentTargetRangeCoefficients.c[2]);
    g = Limit(g, g_unitRange[0], g_unitRange[1]);
    if (self->attackAngleLimit < g * bearing) {
        return 0;
    }
    if (g_gameTime[0] < self->nextAttackTime) {
        return 0;
    }
    if (self->projectilePool != 0 && HasObjectPoolChoice((ObjectPool*)self->projectilePool) == 0) {
        return 0;
    }
    return 1;
}


void DrawAgent(Agent* self, void* unused1, void* unused2)
{
    DrawTurningCollider(self, unused1, unused2);
}

// True for a valid clip slot index (0 to 16).
s32 IsAgentSlotIndex(s32 index)
{
    return (u32)index < 17;
}


void SetAgentStateClipId(Agent* self, s32 index, s32 value)
{
    if (IsAgentSlotIndex(index)) {
        self->stateClips[index].id = value;
    }
}


// Stores a clip id for a state slot and resolves its animation object (none for -1).
void SetAgentStateClip(Agent* self, s32 index, s32 value)
{
    if (IsAgentSlotIndex(index)) {
        IdObjectSlot* p = &self->stateClips[index];
        p->id = value;
        if (value == -1) {
            p->obj = 0;
        } else {
            p->obj = ResolveAgentClip(self, value);
        }
    }
}


void* GetAgentStateClip(Agent* self, s32 index)
{
    if (IsAgentSlotIndex(index) == 0)
        return 0;
    return self->stateClips[index].obj;
}

// Adds an extra clip (a hit mask and a clip id) to the agent's list of at most 4; ResolveAgentClips
// resolves the ids.
void AddAgentExtraClip(Agent* self, s32 a1, s32 a2)
{
    s32 n = self->extraClipCount;
    if ((u32)n < 4) {
        self->extraClipCount = n + 1;
        PendingAgentEntry* p = &self->extraClips[n];
        p->mask = a1;
        p->id = a2;

    }
}

void MoveObjectAnimationTrackToEnd(Animation* a0, BaseObject* owner);

// Finds the animation object with the id in the world and prepares it for this agent (disabled,
// tracks moved to the end, started); returns it or 0.
void* ResolveAgentClip(Agent* self, s32 id)
{
    Animation* item = (Animation*)FindFirstObjectById(self->world, 0x101, id, self->copySource);
    if (item != 0) {
        item->enabled = 0;
        MoveObjectAnimationTrackToEnd(item, self);
        ResolveAndStartObject(item);
    }
    return item;
}


// Looks up the animation objects of the 17 state clips and of the extra clip list by their ids and
// marks each id used (-1).
void ResolveAgentClips(Agent* self)
{
    s32 i = 16;
    IdObjectSlot* slot = self->stateClips;
    do {
        if (slot->id != -1) {
            slot->obj = ResolveAgentClip(self, slot->id);
            slot->id = -1;
        }
        i--;
        slot++;
    } while (i >= 0);

    s32 j = 0;
    if (self->extraClipCount > 0) {
        do {
            PendingAgentEntry* late = &self->extraClips[j];
            if (late->id != -1) {
                late->obj = ResolveAgentClip(self, late->id);
                late->id = -1;
            }
            j++;
        } while (j < self->extraClipCount);

    }
}

// Script built-in: stores the member group id; PostLoadAgent looks it up.
void SetAgentMemberGroupId(Agent* self, s32 v)
{
    self->memberGroupId = v;
    self->hasMemberGroupId = 1;
}

// Script built-in: stores the target set id that StartAgent looks up; targets must be in that set.
void SetAgentProjectilePoolId(Agent* self, s32 v)
{
    self->projectilePoolId = v;
    self->hasProjectilePoolId = 1;
}


void SetAgentSecondaryClipId(Agent* self, s32 index, s32 value)
{
    if (IsAgentSlotIndex(index))
        self->secondaryClips[index].id = value;
}


// Looks up the objects of the 17 secondary clips by id and starts each one that is found.
void ResolveAgentSecondaryClips(Agent* self)
{
    for (s32 i = 16; i >= 0; i--) {
        IdObjectSlot* e = &self->secondaryClips[16 - i];
        if (e->id != -1) {
            void* r = FindFirstObjectById(self->world, 0x101, e->id, self);
            e->obj = r;
            if (r != 0) ResolveAndStartObject((BaseObject*)r);
        }
    }
}

// Adds a mesh key object and a message kind to the agent's list of at most 4;
// CollideAgentWithObject tests each entry.
void AddAgentAttackPart(Agent* self, s32 a, s32 b)
{
    u32 n = self->attackPartCount;
    if (n < 4) {
        self->attackPartCount = n + 1;
        AgentMeshKey* e = &self->attackParts[n];
        e->key = a;
        e->messageKind = b;
    }
}


// Sets the path graph object by id (-1 for none); a different object invalidates the current path.
// Does nothing when the id finds no object.
void SetAgentPathObjectId(Agent* self, s32 index)
{
    PointGraphObject* v;
    if (index == -1) {
        v = 0;
    } else {
        v = (PointGraphObject*)FindFirstObjectByIdMode4(self->world, index, self);
        if (v == 0)
            return;
    }
    if (v != self->pathGraph)
        self->pathValid = 0;
    self->pathGraphId = index;
    self->pathGraph = v;
}


// Slot 98 of the agent: picks the target (the primary one, else the secondary, else the active
// switched collider, dropped when the latter refuses it), tells the old target (slot 24) and the
// new one (slot 23) when it changes and returns it.
void* SelectAgentTarget(Agent* self)
{
    void* s0;
    if (self->decoyTarget != 0) {
        s0 = self->decoyTarget;
    } else if (self->hasSecondaryTarget != 0) {
        s0 = self->secondaryTarget;
    } else {
        s0 = GetActiveSwitchedCollider();
    }
    void* v = GetActiveSwitchedCollider();
    if (v != 0 && v == s0) {
        s32 r = ((SwitchedCollider*)s0)->desc05()->m4D((SwitchedCollider*)s0);
        s0 = (r == 2) ? 0 : s0;
    }
    void* a0 = self->target;
    if (s0 == a0) {
        return s0;
    }
    if (a0 != 0) {
        ((BaseObject*)a0)->desc->m18((BaseObject*)a0, self);
    }
    if (s0 != 0) {
        ((BaseObject*)s0)->desc->m17((BaseObject*)s0, self);
    }
    self->target = s0;
    return s0;
}

// Writes the agent's current target (slot 98) to *out.
void StoreAgentTarget(Agent* self, s32* out)
{
    *out = (s32)self->desc08()->m62(self);
}

// Sets the secondary target, which SelectAgentTarget uses when there is no primary one.
void SetAgentSecondaryTarget(Agent* self, void* value)
{
    self->secondaryTarget = value;
    self->hasSecondaryTarget = 1;

}


// Picks the agent's secondary target among the objects with its secondary target key: the one whose
// position, led ahead by its horizontal velocity, is nearest the agent's own led position (the
// current pick counts as half as far, so it is kept unless another is clearly nearer).
void PickAgentSecondaryTarget(Agent* self)
{
    PlacedObject* found[0x20];
    Vec4 vel;
    Vec4 here;
    Vec4 there;
    Vec4 lead;
    s32 n = GatherObjectsByMode(self->world, 5, self->secondaryTargetKey, 0, 0x20, found);
    PlacedObject* pick = 0;
    f32 best = 3.40282347e+38f;
    vel = self->v150;
    vel.z = 0.0f;
    Vu0::Vec k;
    k.q = Vu0::FromFloatAt(g_agentLeadTime);
    *(Vu0::Vec*)&lead = k;
    Vu0::Q(here) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(vel), Vu0::Q(lead));
    for (s32 i = 0; i < n; i++) {
        PlacedObject* obj = found[i];
        vel = obj->v150;
        vel.z = 0.0f;
        Vu0::Q(there) = Vu0::MulAddX(Vu0::Q(obj->pos), Vu0::Q(vel), k.q);
        *(Vu0::Vec*)&lead = k;
        u128 delta = Vu0::Sub(Vu0::Q(here), Vu0::Q(there));
        f32 d = Vu0::ToFloat(Vu0::Dot(delta, delta));
        if (obj == self->secondaryTarget) {
            d *= 0.5f;
        }
        if (d < best) {
            best = d;
            pick = obj;
        }
    }
    self->secondaryTarget = pick;
    self->hasSecondaryTarget = 1;
}

// Sets the primary target, the first choice of SelectAgentTarget.
void SetAgentDecoyTarget(Agent* self, void* value)
{
    self->decoyTarget = value;
}



// Slot 0x100 of the agent: the friction and bounce of a contact: fixed constants while contacts are
// disabled, else its contact value as friction when slot 86 accepts, else zeros.
void ComputeAgentContactValue(Agent* self, BodyContact* out, s32 end)
{
    if (self->contactsDisabled != 0) {
        f32 a = g_agentDisabledContactFriction;
        f32 b = g_agentDisabledContactBounce[0];
        out->friction = a;
        out->bounce = b;
    } else {
        if (((s32 (*)(Agent*, void*, s32))self->desc06()->m56)(self, out, end) != 0) {
            f32 t = self->contactValue;
            out->bounce = 0.0f;
            out->friction = t;
        } else {
            out->friction = 0.0f;
            out->bounce = 0.0f;
        }
    }
}


// Slot 62 of the agent: the turning collider's limit, and with contacts disabled a contact flagged
// 0x12 whose surface normal points up (z above 0.7) gets no limit.
void ClampAgentContactLimit(Agent* self, s32 flags, ContactLimit03* out)
{ ClampTurningColliderContactLimit(self, flags, out);
    if (self->contactsDisabled != 0) { if ((flags & 0x12) == 0x12) { if (0.7f < out->contact->normal.z) { out->limit = 0; } } } }

// Sets the target angle limit from degrees (stored in radians).
void SetAgentAttackAngleDegrees(Agent* self, f32 value) { self->attackAngleLimit = value * 0.017453294f; }


void AddAgentStateTrigger(Agent* self, StateTrigger* value)
{
    AddAgentSquadStateTrigger((AgentSquad*)self->squad, value);
}

// Adds a group of four clip ids (at most 8 groups); EnterAgentState looks for the old and new clip
// in one group to carry a blend over.
void AddAgentClipGroup(Agent* self, s32 a, s32 b, s32 c, s32 d) { if ((u32)self->clipGroupCount < 8) { AgentClipGroup* e = &self->clipGroups[self->clipGroupCount]; self->clipGroupCount++; e->ids[0] = a; e->ids[1] = b; e->ids[2] = c; e->ids[3] = d; } }

struct FaceRef;
struct PooledContact;
s32 IsObjectOfKind(BaseObject* list, s32 key);

// The agent's collision callback: adds a probe contact unless contacts are disabled and, for its
// own target (or a parentless object of kind 0x4C), adds the mesh contacts between each attached
// mesh key object and the other collider into hitContacts, which DeliverAgentAttackHits reads.
void CollideAgentWithObject(Agent* a0, Collider* a1, s32 a2, FaceRef* a3, u8* a4, void* a5)
{
    if (a0->contactsDisabled == 0) {
        AddTurningColliderProbeContact(a0, a1, a4, a5);
    }
    if (a1 != a0->desc08()->m62(a0)) {
        if (a1->parent != 0) {
            return;
        }
        if (IsObjectOfKind(a1, 0x4C) == 0) {
            return;
        }
    }
    for (s32 i = 0; i < a0->attackPartCount; i++) {
        AgentMeshKey* e = &a0->attackParts[i];
        if (IsObjectAttached((Collider*)e->obj) != 0) {
            if (a1->flags538 & 0x10000000000ULL) {
                AddMeshContacts(a1, a1->radius3CC, &a1->v140, (Collider*)e->obj,
                              ((Collider*)e->obj)->tree.count,
                              (FaceRef*)((Collider*)e->obj)->tree.nodes, 0, (PooledContact**)&a0->attackContacts);
            } else if (a3 != 0) {
                CreateMeshPairContacts((Collider*)e->obj, a1, a2, a3, a4, (PooledContact**)&a0->attackContacts);
            }
        }
    }
}

s32 IsObjectOfKind(BaseObject* list, s32 key);
void SetPlayerState(Player* self, s32 state, s32 sub);

// Gives the other object the agent's launch velocity (at +0xAB0) and, when it is the player, puts
// the player into state 4 with 0x2B.
void LaunchObjectWithAgentVelocity(Agent* self, PlacedObject* other)
{
    other->desc02()->m20(other, &self->launchVelocity);
    if (IsObjectOfKind(other, 7) != 0) {
        SetPlayerState((Player*)other, 4, 0x2B);
    }
}

void ComputeObjectMotionInFrame(PlacedObject* self, PlacedObject* top, Vec4* origin, Vec4* vel, Vec4* velSum, Vec4* spin, Vec4* spinSum);

// A query for the node an agent's contact leads to: the agent, the part it touched and where
// the agent is.
inline void InitAgentContactQuery(NodeQuery* q, Agent* self, Collider* part)
{
    FillMemory(q, 0, 0x40);
    q->pos = self->v140;
    q->hold = part;
    q->p00 = self;
}

// Acts on the contacts CollideAgentWithObject gathered: for the first contact one of its mesh key
// objects makes with another object, it sends that object an owner message (for a launch it sets
// launchVelocity, boosted and clamped from the part's motion) or else runs a node query, then frees
// the contacts. Skipped briefly after the player has just attacked this agent.
void DeliverAgentAttackHits(Agent* self)
{
    void* target = self->desc08()->m62(self);
    if (target == 0) {
        return;
    }
    if (self->contactsDisabled == 0) {
        BodyContact* head = self->attackContacts;
        if (head == 0) {
            goto out;
        }
        Player* p = g_player;
        if (target == p || target == self->decoyTarget) {
            if (self->sparePlayerContacts == 0) {
                void* h = p->aimTarget;
                if (h != 0) {
                    h = ((BaseObject*)h)->parent;
                    if (h != 0 && ((PlacedObject*)h)->root == self) {
                        switch (p->aimMode) {
                        case 4:
                        case 5:
                        case 6:
                        case 7:
                            if (g_gameTime[0] - p->aimStartTime < 0.25f) {
                                goto out;
                            }
                        }
                        if (g_player->state == PLAYER_STATE_DIVE && g_gameTime[0] - g_player->stateStartTime < 0.25f) {
                            goto out;
                        }
                        switch (g_player->subState) {
                        case 7:
                        case 8:
                            if (g_gameTime[0] - g_player->subStateStartTime < 0.25f) {
                                goto out;
                            }
                        }
                    }
                }
            }
        }
        for (BodyContact* c = head; c != 0; c = c->next) {
            s32 j = (c->end[0].body != (Collider*)self);
            s32 i;
            AgentMeshKey* e;
            for (i = 0; i < self->attackPartCount; i++) {
                e = &self->attackParts[i];
                if (e->obj == c->end[j].part && IsObjectAttached((Collider*)e->obj) != 0) {
                    break;
                }
            }
            if (i < self->attackPartCount) {
                ContactEnd03* other = &c->end[1 - j];
                Collider* part = other->part;
                HitRequest msg;
                Vec4 vel;
                if (IsObjectOfKind(part, 5) != 0) {
                    InitHitRequest(&msg, e->messageKind, self);
                    switch (msg.mode) {
                    case HIT_KIND_KNOCKDOWN:
                        if (self->usesPitch != 0) {
                            msg.fn = (void (*)(void))LaunchObjectWithAgentVelocity;
                            self->launchVelocity = g_zeroVector;
                            break;
                        }
                    case HIT_KIND_KNOCKBACK:
                        ComputeObjectMotionInFrame(c->end[j].part, 0, &c->end[1 - j].point, &vel, 0, 0, 0);
                        Vu0::Q(vel) = Vu0::MulX(Vu0::Vec::Of(vel), Vu0::Vec::Scalar(g_agentHitVelocityBoost + 1.0f)).q;
                        ClampVectorLength(&vel, &vel, g_agentHitMaxSpeed);
                        vel.z = g_agentHitMinUpSpeed >? vel.z;
                        msg.fn = (void (*)(void))LaunchObjectWithAgentVelocity;
                        self->launchVelocity = vel;
                        break;
                    }
                    ((SwitchedCollider*)part)->desc05()->m4C((SwitchedCollider*)part, &msg);
                } else {
                    NodeQuery q;
                    InitAgentContactQuery(&q, self, part);
                    ComputeObjectMotionInFrame(c->end[j].part, 0, &other->point, &q.dir, 0, 0, 0);
                    q.kind = 2;
                    FindNodeForQuery(&q, 0, 0);
                }
                for (i = 0; i < self->attackPartCount; i++) {
                    ((BaseObject*)self->attackParts[i].obj)->desc->m03((BaseObject*)self->attackParts[i].obj);
                }
                break;
            }
        }
    }
out:
    FreePooledContactChain(self->world, self->attackContacts);
    self->attackContacts = 0;
}

void StopAnimationPlayer(AnimationPlayer* self);
void FindNearestAnimationPathTime(Animation* self, PlacedObject* owner, f32 start, Vec4* point, f32* outT, Vec4* outPos,
                   Vec4* outDir);

// Replaces the agent's main clip: ends the running player, asks for a state change when the squad
// state is 0, and seeks the new clip to the point nearest the agent.
void SetAgentMainClip(Agent* self, void* value)
{
    void* p;

    if (value == self->mainClip) {
        return;
    }
    p = self->mainPlayer;
    if (p != 0) {
        StopAnimationPlayer((AnimationPlayer*)p);
        self->mainPlayer = 0;
    }
    self->mainClip = value;
    if (GetAgentSquadState(self) == AGENT_SQUAD_STATE_CALM) {
        self->requestedState = AGENT_STATE_DECIDE;
        self->requestBits = self->requestBits | 1;
    }
    p = self->mainClip;
    if (p != 0) {
        FindNearestAnimationPathTime((Animation*)p, self, 0.0f, &self->v140, &self->savedClipTime, 0, 0);
    }
}

// Slot 71 of the agent: accepts a launch request (1) and does nothing with it.
s32 RequestAgentLaunch(Agent* self, void* source, TrackedNodeOffer* offer)
{
    return 1;
}

// Slot 0x16C of the agent: always 0 (subclasses override it).
s32 CanAgentSeeTarget(void)
{
    return 0;
}

// What func_001CB3D0 reads of the player's f23A0 and f23A8: a word that, set, ends the test.
struct Blocker_23A0 {
    u8 pad00[0x54];
    s32 untargetable;       // 0x54: non-zero when the object the player holds stops agents targeting it
};
struct Blocker_23A8 {
    u8 pad00[0x6C];
    s32 untargetable;       // 0x6C: non-zero when the object the player holds stops agents targeting it
};

s32 IsObjectOfKind(BaseObject* list, s32 key);

// Whether the agent should leave the player alone: only when its target is the player in state 6,
// by target mode: mode 3 under some world save bits, modes 0 and 1 by the side of the agent the
// player's heading axis points to (unless the object it holds says otherwise), mode 2 in
// sub-state 0x10.
s32 IsPlayerHiddenFromAgent(Agent* self)
{
    Player* t = (Player*)self->desc08()->m62(self);
    if (IsObjectOfKind(t, 7) == 0) {
        return 0;
    }
    if (t->state != 6) {
        return 0;
    }
    Vec4 d;
    // The difference is kept, and a copy of it stored and used up in case 0 (vmove).
    u128 diff = Vu0::Sub(Vu0::Q(t->v140), Vu0::Q(self->v140));
    u128 dv = Vu0::Copy(diff);
    Vu0::Q(d) = dv;
    switch (t->contextMode) {
    case PLAYER_CONTEXT_MODE_INVISIBLE:
        if (GetUsableVaultRewards() & (VAULT_REWARD_INVISIBILITY | VAULT_REWARD_INVISIBLE_MOVE)) {
            return 1;
        }
        break;
    case PLAYER_CONTEXT_MODE_SNEAK:
        if (t->targetCurve != 0 && ((Blocker_23A0*)t->targetCurve)->untargetable != 0) {
            return 0;
        }
        if (t->targetPoint != 0 && ((Blocker_23A8*)t->targetPoint)->untargetable != 0) {
            return 0;
        }
        if (Vu0::ToFloat(Vu0::Dot(dv, Vu0::Q(t->m110.r[0]))) > 0.0f) {
            return 1;
        }
        break;
    case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
        if (t->targetCurve != 0 && ((Blocker_23A0*)t->targetCurve)->untargetable != 0) {
            return 0;
        }
        if (t->targetPoint != 0 && ((Blocker_23A8*)t->targetPoint)->untargetable != 0) {
            return 0;
        }
        if (Vu0::ToFloat(Vu0::Dot(diff, Vu0::Q(t->m110.r[0]))) < 0.0f) {
            return 1;
        }
        break;
    case PLAYER_CONTEXT_MODE_BARREL:
        if (t->subState == 0x10) {
            return 1;
        }
        break;
    }
    return 0;
}


// True when facing is locked, +0xB80 is set or the player is seeking; SetAgentFacingAngles tests
// it.
s32 IsAgentFacingBlocked(Agent* self)
{
    s32 r = 0;
    Player* g;
    if (self->facingLocked != 0) {
        goto set;
    }
    if (self->fB80 != 0) {
        r = 1;
    } else {
        g = g_player;
        if (g != 0 && g->stunActive != 0) {
set:
            r = 1;
        }
    }
    return r;
}


void* CreateTypedRecord(s32 index, void* a1, BaseObject* a2, s32 a3, s32 a4);
void AppendQueuedCall(World* self, void* code, void* arg, s32 c, s32 d);

// Creates a keeper record (class 0x89) and queues GroupAnimationEventObjects on it; StartAgent
// calls it.
void* CreateAgentSquad(void* a0)
{
    void* obj = CreateTypedRecord(0x89, a0, 0, 0x436, -1);
    AppendQueuedCall(g_currentWorld, (void*)GroupAnimationEventObjects, obj, 0, 0);
    return obj;
}


// Slot 0 of the keeper: base init and the selected id set to -1.
void InitAgentSquad(AgentSquad* self)
{
    InitObject(self);
    self->selectedId = -1;
}


// Adds an agent to the keeper's list of at most 16, setting the keeper to state 0 when the list was
// empty.
void AddAgentSquadMember(AgentSquad* self, Agent* value)
{
    u32 n;

    if (self->members.count == 0) {
        SetAgentSquadState(self, AGENT_SQUAD_STATE_CALM);
    }
    n = self->members.count;
    if (n < 0x10) {
        self->members.found[n] = value;
        self->members.count = n + 1;
    }
}

// Adds a wanted id to the keeper's owned group while it has fewer than 16.
void AddAgentSquadMemberId(AgentSquad* self, s32 value) { u32 i = self->members.wantedCount; if (i < 16) { self->members.wanted[i] = value; self->members.wantedCount = i + 1; } }

// Adds a wanted id to the keeper's listed group while it has fewer than 16.
void AddAgentSquadSearchSpotId(AgentSquad* self, s32 value) { u32 i = self->searchSpots.wantedCount; if (i < 16) { self->searchSpots.wanted[i] = value; self->searchSpots.wantedCount = i + 1; } }


// Removes an agent from the keeper's member list and sets the keeper to state 3 when none are left.
void RemoveAgentSquadMember(AgentSquad* self, Agent* value)
{
    s32 i = 0;
    if (self->members.count > 0) {
        for (; i < self->members.count; i++) {
            if (self->members.found[i] == value) break;
        }
        if (i >= self->members.count) return;
        s32 n = self->members.count;
        if (i < n) {
            s32 m = n - 1;
            self->members.count = m;
            Agent** d = &self->members.found[i];
            CopyMemory(d, d + 1, (m - i) * 4);
            if (self->members.count <= 0) {
                SetAgentSquadState(self, AGENT_SQUAD_STATE_EMPTY);
            }
        }
    }
}



// Resolves the squad's lists of wanted ids into agents: each found object of the owned list
// is added to its members and told its squad, and each of the listed list is added to the keeper's
// list, up to 16 of each.
void ResolveAgentSquadIds(AgentSquad* a0)
{
    for (s32 i = 0; i < a0->members.wantedCount; i++) {
        Agent* r = (Agent*)FindFirstObjectByIdMode4(g_currentWorld, a0->members.wanted[i], a0);
        if (r != 0) {
            s32 n = a0->members.count;
            if ((u32)n < 16) {
                a0->members.found[n] = r;
                a0->members.count = n + 1;
                r->squad = a0;
            }
        }
    }
    for (s32 i = 0; i < a0->searchSpots.wantedCount; i++) {
        Agent* r = (Agent*)FindFirstObjectByIdMode4(g_currentWorld, a0->searchSpots.wanted[i], a0);
        if (r != 0) {
            s32 n = a0->searchSpots.count;
            if ((u32)n < 16) {
                a0->searchSpots.found[n] = r;
                a0->searchSpots.count = n + 1;
                            }
        }
    }
}

// The 48-byte record CreateRecord2505C0 makes for a group of StateResetObject objects: the keeper at +0x2C.
struct ItemTimeoutGroup {
    u8 pad0[0x2C];
    void* keeper;           // 0x2C
};
// What GatherAnimationEventObjects hands back for one agent: the objects and their count.
struct GatheredStateResetObjects {
    s32 count;
    StateResetObject** items;
};

void GatherAnimationEventObjects(Animation* self, BaseObject* ctx, s32* outCount, BaseObject*** outArr);

// Groups the state objects that the members' main clips refer to: for each member agent it gathers
// the objects its clip triggers and gives each its own timeout group (owned by the keeper), putting
// objects with the same id (id2E0) of later members into the same group.
void GroupAnimationEventObjects(AgentSquad* self)
{
    GatheredStateResetObjects* arr;
    s32 i;
    s32 j;
    s32 k;
    s32 m;

    PushBackMemoryMark();
    arr = (GatheredStateResetObjects*)AllocateZeroedBackMemory(self->members.count * 8);
    for (i = 0; i < self->members.count; i++) {
        Agent* agent = self->members.found[i];
        if (agent->mainClip != 0) {
            GatherAnimationEventObjects((Animation*)agent->mainClip, agent, &arr[i].count, (BaseObject***)&arr[i].items);
        }
    }
    for (i = 0; i < self->members.count; i++) {
        GatheredStateResetObjects* e = &arr[i];
        for (j = 0; j < e->count; j++) {
            StateResetObject* node = e->items[j];
            if (node->group == 0) {
                node->group = CreateRecord2505C0();
                ((ItemTimeoutGroup*)node->group)->keeper = self;
                AppendToSmallList((StateResetGroup*)node->group, node);
                if (node->id2E0 != -1) {
                    for (k = i + 1; k < self->members.count; k++) {
                        GatheredStateResetObjects* e2 = &arr[k];
                        for (m = 0; m < e2->count; m++) {
                            StateResetObject* item = e2->items[m];
                            if (item->id2E0 == node->id2E0) {
                                item->group = node->group;
                                AppendToSmallList((StateResetGroup*)node->group, item);
                            }
                        }
                    }
                }
            }
        }
    }
    PopBackMemoryMark();
}

void AppendQueuedCall(World* self, void* code, void* arg, s32 c, s32 d);


// Queues UpdateAgentSquad on the world once, unless the keeper is in state 3 or already queued;
// UpdateAgent calls it.
void QueueAgentSquadUpdate(AgentSquad* a0)
{
    AgentSquad* self = a0;
    if (self->state == AGENT_SQUAD_STATE_EMPTY) {
        return;
    }
    if (self->queued != 0) {
        return;
    }
    {
        s32 one = 1;
        void* owner = *(void**)&g_currentWorld;
        self->queued = one;
        AppendQueuedCall((World*)owner, (void*)(void (*)(void*))UpdateAgentSquad, self, -1, 0);
    }
}

// The target (slot 98) of the keeper's first member.
void* GetAgentSquadTarget(AgentSquad* self)
{
    Agent* item = self->members.found[0];
    return item->desc08()->m62(item);
}



// The keeper's queued update: unless in state 3, records whether any member is free and changes
// state until ChooseAgentSquadState keeps the current one.
void UpdateAgentSquad(AgentSquad* self)
{
    s32 v;

    self->queued = 0;
    if (self->state != AGENT_SQUAD_STATE_EMPTY) {
        self->targetSeen = DoesAnyAgentSquadMemberSeeTarget(self);
        for (;;) {
            v = ChooseAgentSquadState(self);
            if (v == self->state) {
                break;
            }
            SetAgentSquadState(self, v);
        }
    }
}

struct PlayingSound;
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* p2, Vec4* p3,
                   f32 fa, f32 fb, f32 fc, f32 fd, f32 fe, f32* p4, U64P* p5);


// Chooses the squad's next state (0, 1 or 2) from whether any member is free: state 0 goes to
// 2 when one is (with a sound if no member is of kind 9), state 1 to 2 when one is free or to 0
// when the members' poll succeeds, and state 2 back to 1 when none is.
s32 ChooseAgentSquadState(AgentSquad* self)
{
    s32 state = self->state;
    s32 i;

    switch (state) {
    case AGENT_SQUAD_STATE_CALM:
        if (self->targetSeen != 0) {
            for (i = 0; i < self->members.count; i++) {
                if (IsObjectOfKind(self->members.found[i], 9) == 0) {
                    break;
                }
            }
            if (i >= self->members.count) {
                StartSoundEffect(0x3F, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            }
            state = AGENT_SQUAD_STATE_ALERTED;
        }
        break;
    case AGENT_SQUAD_STATE_SEARCHING:
        if (self->targetSeen != 0) {
            state = AGENT_SQUAD_STATE_ALERTED;
        } else if (AreAgentSquadMembersDoneSearching(self) != 0) {
            state = AGENT_SQUAD_STATE_CALM;
        }
        break;
    case AGENT_SQUAD_STATE_ALERTED:
        if (self->targetSeen == 0) {
            state = AGENT_SQUAD_STATE_SEARCHING;
        }
        break;
    }
    return state;
}

// True when some member answers that it is free; the keeper then also takes its target's position.
s32 DoesAnyAgentSquadMemberSeeTarget(AgentSquad* self)
{
    s32 i = 0;
    Agent** p = self->members.found;
    for (;;) {
        if (!(i < self->members.count)) {
            return 0;
        }
        Agent* it = *p;
        if (it->desc08()->m57(it) != 0) {
            break;
        }
        p++;
        i++;
    }
    if (!(i < self->members.count)) {
        return 0;
    }
    {
        PlacedObject* r = (PlacedObject*)GetAgentSquadTarget(self);
        if (r != 0) {
            self->lastSeenTargetPos = r->v140;
        }
    }
    return 1;
}

// Asks every member for its search answer: any 2 gives 1 at once, any 0 makes the result 0,
// otherwise 1.
s32 AreAgentSquadMembersDoneSearching(AgentSquad* a0)
{
    s32 result = 1;
    for (s32 i = 0; i < a0->members.count; i++) {
        Agent* o = a0->members.found[i];
        s32 v = o->desc08()->m58(o);
        switch (v) {
        case 1: break;
        case 0: result = 0; break;
        case 2: return 1;
        }
    }
    return result;
}

// Adds a trigger to the keeper's list of at most 4 unless it is already in it.
void AddAgentSquadStateTrigger(AgentSquad* self, StateTrigger* value) { for (s32 i = 0; i < self->triggerCount; i++) if (value == self->triggers[i]) return; s32 i = self->triggerCount; if ((u32)i < 4) { s32 next = i + 1; self->triggers[i] = value; self->triggerCount = next; } }

void SetStateTriggerStateFromMessage(StateTrigger* object, s32 mode);

// Passes a mode to each of the keeper's state triggers; SetAgentSquadState sends 1, 0 and 2 on
// entering states 0, 2 and 3.
void SetAgentSquadTriggerStates(AgentSquad* self, s32 mode)
{
    for (s32 i = 0; i < self->triggerCount; i++) {
        SetStateTriggerStateFromMessage(self->triggers[i], mode);
    }
}


extern f32 g_gameClock[];

struct SoundLevelEntry;

// Changes the squad's state. Leaving 2 removes its sound level and gives each member a random
// state-8 deadline; leaving 1 gives each a random state-6 deadline. Entering 2 pushes the sound
// level 0x6B and sets the trigger states and the members' fBF8 times, entering 1 assigns the
// members' places, and 0 and 3 set the triggers' states to 1 and 2.
void SetAgentSquadState(AgentSquad* self, s32 ns)
{
    s32 i;
    if (self->state == ns)
        return;
    switch (self->state) {
    case AGENT_SQUAD_STATE_ALERTED:
        RemoveSoundLevelAndRecompute((SoundLevelEntry*)self->alertSoundLevel);
        i = 0;
        self->alertSoundLevel = 0;
        if (self->members.count > 0) {
            Agent** p = self->members.found;
            do {
                Agent* it = *p;
                f32 t = g_gameClock[1];
                i++;
                f32 r = RandomFloatInRange(g_agentLoseTargetDelayRange[0], g_agentLoseTargetDelayRange[1]);
                it->loseTargetTime = g_gameClock[1] + r;
                p++;
            } while (i < self->members.count);
        }
        break;
    case AGENT_SQUAD_STATE_SEARCHING: {
        s32 j = 0;
        if (self->members.count > 0) {
            Agent** p = self->members.found;
            do {
                f32 t = g_gameClock[1];
                j++;
                f32 r = RandomFloatInRange(g_agentSearchTimeRange[0], g_agentSearchTimeRange[1]);
                (*p)->searchEndTime = g_gameClock[1] + r;
                p++;
            } while (j < self->members.count);
        }
        break;
    }
    }
    switch (ns) {
    case AGENT_SQUAD_STATE_ALERTED:
        i = 0;
        self->alertSoundLevel = PushSoundLevel(0x6B);
        SetAgentSquadTriggerStates(self, 0);
        if (self->members.count > 0) {
            Agent** p = self->members.found;
            do {
                Agent* it = *p;
                if (it->desc08()->m57(it) != 0) {
                    it->alertReactTime = g_gameClock[1];
                } else {
                    f32 r = RandomFloatInRange(g_agentAlertReactDelayRange[0], g_agentAlertReactDelayRange[1]);
                    it->alertReactTime = g_gameClock[1] + r;
                }
                i++;
                p++;
            } while (i < self->members.count);
        }
        break;
    case AGENT_SQUAD_STATE_SEARCHING:
        AssignAgentSquadSearchSpots(self);
        break;
    case AGENT_SQUAD_STATE_CALM:
        SetAgentSquadTriggerStates(self, 1);
        break;
    case AGENT_SQUAD_STATE_EMPTY:
        SetAgentSquadTriggerStates(self, 2);
        break;
    }
    self->state = ns;
    self->stateSince = g_gameClock[1];
}


static inline s32 MinOfCounts(s32 a, s32 b)
{
    return a < b ? a : b;
}

// Places the owned members: each of the first ones on the listed object nearest the target
// (taken once, in a zeroed back-memory array), with its heading; the rest at random around the
// target, on a ring whose radius grows with their count.
void AssignAgentSquadSearchSpots(AgentSquad* self)
{
    Vec4 offset;
    Mat3 rot;
    Vec4 pos;
    s32 i = 0;
    PushBackMemoryMark();
    s32* used = (s32*)AllocateZeroedBackMemory(self->searchSpots.count << 2);
    while (i < MinOfCounts(self->members.count, self->searchSpots.count)) {
        Agent* member = self->members.found[i];
        s32 best = -1;
        f32 bestDist = 3.4028235e+38f;
        for (s32 j = 0; j < self->searchSpots.count; j++) {
            if (used[j] == 0) {
                GetObjectWorldPosition(self->searchSpots.found[j], &pos);
                f32 d = Vu0::Distance(self->lastSeenTargetPos, pos);
                if (d < bestDist) {
                    bestDist = d;
                    best = j;
                }
            }
        }
        used[best] = 1;
        Agent* m = self->searchSpots.found[best];
        i++;
        GetObjectWorldPosition(m, &member->searchSpot);
        GetObjectWorldRotation(m, &rot);
        member->searchHeading = ArctangentOfRatio(rot.r[0].y, rot.r[0].x);
    }
    PopBackMemoryMark();
    if (i != self->members.count) {
        f32 cnt = (f32)self->members.count;
        f32 radius = cnt * g_agentSquadSearchSpacing[0] * 0.15915494f;
        f32 step = 6.2831855f / cnt;
        PlacedObject* target = (PlacedObject*)GetAgentSquadTarget(self);
        f32 ang0;
        if (target != 0) {
            ang0 = ArctangentOfRatio(target->v150.y, target->v150.x);
        } else {
            ang0 = 0.0f;
        }
        for (; i < self->members.count; i++) {
            Agent* m = self->members.found[i];
            f32 r = RandomFloatInRange(g_agentSquadSearchAngleJitter[0], g_agentSquadSearchAngleJitter[1]);
            f32 ang = WrapAngle(ang0 + r * step);
            f32 r2 = RandomFloatInRange(g_agentSquadSearchRadiusScale.c[0], g_agentSquadSearchRadiusScale.c[1]);
            ComputePolarOffset((Vec3*)&offset, ang, r2 * radius, 0.0f);
            u128 q = Vu0::Add(Vu0::Q(self->lastSeenTargetPos), Vu0::Q(offset));
            m->searchHeading = ang;
            Vu0::Q(m->searchSpot) = q;
            ang0 = WrapAngle(ang0 + step);
        }
    }
}

LINKER_REMNANT(func_001CC3F8);




