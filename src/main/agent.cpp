// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "assist_controller.h"
#include "game_clock.h"
#include "object_event.h"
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
#include "counted_collider.h"
#include "fpu.h"
#include "globals.h"
#include "guard_squad.h"
#include "flag_table.h"
#include "state_reset_object.h"
#include "object_pool.h"
#include "animation.h"
#include "attachment.h"
#include "aim_blend_grid.h"
#include "hit_request.h"
#include "anim_curve.h"
#include "vu0.h"
#include "object_finder.h"
#include "path_curve_object.h"
#include "point_object.h"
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
#include "functions/collider_span.h"
#include "functions/player.h"
#include "functions/pose_source.h"
#include "functions/script_machine.h"
#include "functions/world.h"
#include "functions/placed_object.h"

// A quadratic in t (c[0] + t * (c[1] + t * c[2])) on 16 bytes, as in hit_count_collider: the file's
// .data starts on 16 (0x274C18 to 0x274C20 is padding after the previous file's), and 0x274C54
// to 0x274C5F is the quadratic's own.
struct __attribute__((aligned(16))) PaddedQuadratic { f32 c[3]; };

struct AgentLinks {
    u8 pad00[0x50];
    s32 state;              // 0x50
    u8 pad54[0x58 - 0x54];
    s32 count;              // 0x58
    Agent* found[16];       // 0x5C
};

// What a state change tells the script (event 15): the old state and where the new one is.
struct StateChangeArgs { s32* oldSlot; s32* stateSlot; };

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

// The 48-byte record CreateStateResetGroup makes for a group of StateResetObject objects: the keeper at +0x2C.
struct ItemTimeoutGroup {
    u8 pad0[0x2C];
    void* keeper;           // 0x2C
};
// What GatherAnimationEventObjects hands back for one agent: the objects and their count.
struct GatheredStateResetObjects {
    s32 count;
    StateResetObject** items;
};

typedef void (*AgentMotionFn)(void* self, Agent* agent, s32 a, s32 b, Vec4* out, f32 t, f32 u);
typedef void (*AgentSlotFn)(Agent* self);

extern FlagTable g_flagTable;   // flagged_object.cpp defines it as two byte arrays: retail's two labels
extern f32 g_contactSideSigns[];

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern "C" f32 Arccosine(f32 x);
extern "C" void* CopyBytes(void* dst, const void* src, s32 n);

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
f32 g_guardSearchTimeRange[2] = { 0.0f, 4.0f };
f32 g_guardAlertReactDelayRange[2] = { 0.0f, 1.5f };
f32 g_guardLoseTargetDelayRange[2] = { 0.0f, 0.3f };
float g_guardSquadSearchSpacing[2] = {700.0f, 0.0f};
float g_guardSquadSearchAngleJitter[2] = {-0.200000003f, 0.200000003f};
PaddedQuadratic g_guardSquadSearchRadiusScale = { { 0.800000012f, 1.20000005f, 0.0f } };

// Set-up of a new agent after the turning collider's: state and path graph id are none (-1), the
// target range is up to 300, the retarget delay 0.2 to 0.5 s, the angle limit 0.1745 rad (10
// degrees), all 17 state and secondary clip ids are -1, a flag table index is taken, gravity scale
// is 1.5 and the state deadlines are set to the largest float (never).
void InitAgent(Agent* self)
{
    // The attack range and cooldown, and no state or secondary clip yet.
    InitTurningCollider(self);
    f32 c300 = 300.0f;
    self->state = -1;
    self->pathGraphId = -1;
    self->colliderFlags = (self->colliderFlags & ~((u64)0xF0 << 32)) | ((u64)1 << 37);
    self->attackRangeMax = c300;
    self->attackCooldownMin = 0.2f;
    self->attackCooldownMax = 0.5f;
    self->attackAngleLimit = 0.17453294f;
    self->attackRangeMin = 0;
    s32 i;
    for (i = 16; i >= 0; i--) self->stateClips[i].id = -1;
    f32* leapFractions = &self->leapFractionRange;
    f32* tauntDelays = (f32*)&self->tauntDelayMin;
    s32 noId = -1;
    for (i = 16; i >= 0; i--) self->secondaryClips[i].id = noId;
    // Its own bit of the flag table, set once it is defeated, then the defaults of the leap, taunt,
    // push and fade settings.
    f32 one = 1.0f;
    s32 flagIndex = TakeFlagTableIndex(&g_flagTable);
    s32 on = 1;
    s32 none = -1;
    self->defeatedFlagIndex = flagIndex;
    self->colliderFlags = (self->colliderFlags & ~((u64)0xF0 << 32)) | ((u64)1 << 37);
    self->usesStartPhase = on;
    self->secondaryTargetKey = none;
    self->chaseTurnCoefficients[0] = one;
    self->coinDropCount = none;
    SetSwitchedColliderEnabled(self, 0);
    f32 never = 3.4028235e+38f;
    self->gravityScale = 1.5f;
    self->startPhase = -1.0f;
    self->leapFractionRange = one;
    self->copySource = self;
    self->tauntTime = never;
    self->loseTargetTime = never;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE] = OBJECT_EVENT_FLAG_DAMAGE;
    leapFractions[1] = 2.5f;
    self->tauntDelayMin = 0;
    tauntDelays[1] = 0.8f;
    self->bindingKey = none;
    self->pushTurnFraction = one;
    self->fadesOut = on;
    self->contactValue = 1.25f;
    self->turnsToPush = on;
}

// Slot 10 of the agent: loads the collider, resolves its links and then the state and secondary
// clips.
void LoadAgent(Agent* self, void* stream)
{
    LoadCollider(self, (BufferedStream*)stream);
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
    self->desc->removeFromParent(self);
}

// The agent's start method: resolves its links and clips, creates a squad (adding itself)
// when it has none, takes the first secondary clip as its followed mesh, resolves its mesh key
// objects and target pool, enters state 0 and, if its flag table bit is already set, queues its own
// removal from the world.
void StartAgent(Agent* self)
{
    StartTurningCollider(self);
    ResolveObjectLinks(self, 2, (ObjectLink*)g_agentStartLinks);
    // A guard without a squad gets one of its own.
    if (self->squad == 0) {
        void* squad = CreateGuardSquad(self->world);
        self->squad = squad;
        AddGuardSquadMember((GuardSquad*)squad, self);
    }
    ResolveAgentClips(self);
    // The first secondary clip given is the default and shapes the followed mesh.
    for (s32 i = 0; i < 17; i++) {
        void* item = self->secondaryClips[i].obj;
        if (item != 0) {
            self->followedMesh = item;
            self->defaultSecondaryClip = item;
            self->desc03()->copyMeshesInFrame(self, item, 1);
            break;
        }
    }
    // The attack parts: found by id, marked with flag bit 43 and taken out of the world until an
    // attack uses them.
    s32 j = 0;
    if (self->attackPartCount > 0) {
        u64 bit = 0x8000;
        bit <<= 28;
        AgentMeshKey* key = self->attackParts;
        do {
            Collider* part = (Collider*)FindFirstObjectById(self->world, 0x101, key->key, self);
            key->obj = part;
            if (part != 0) {
                part->colliderFlags |= bit;
                ((Collider*)key->obj)->desc->removeFromParent((Collider*)key->obj);
            }
            key++;
            j++;
        } while (j < self->attackPartCount);
    }
    // The projectile pool: by its id, or the first pool object (class 0x8C) gathered.
    if (self->hasProjectilePoolId != 0) {
        if (self->projectilePoolId != -1) {
            self->projectilePool = (ObjectPool*)FindFirstObjectById(self->world, 0x101, self->projectilePoolId, self);
        }
    } else {
        self->projectilePool = (ObjectPool*)FindFirstObjectByIdGathered(self->world, 0x101, 0x8C, self);
    }
    SetTurningColliderGravityScale(self, self->gravityScale);
    ChangeAgentState(self, AGENT_STATE_DECIDE, 0);
    // A guard already defeated on an earlier visit leaves the world at once.
    if (TestFlagTableBit(&g_flagTable, self->defeatedFlagIndex)) {
        AppendQueuedCall(self->world, (void*)RemoveAgentFromParent, self, 0, 0);
    }
}

// Slot 56 of the agent: true when the base test says so, when obj is in the target set, or in state
// 0xB when obj lacks flag bit 55.
s32 TestAgentMayContact(Agent* self, Collider* other)
{
    if (TestCollidersMayContact(self, other) != 0) {
        return 1;
    }
    if (self->projectilePool != 0) {
        if (IsObjectInPool(self->projectilePool, other) != 0) {
            return 1;
        }
    }
    if (self->state == AGENT_STATE_DEFEATED) {
        if ((other->colliderFlags & ((u64)1 << 55)) == 0) {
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
        AddGuardSquadMember((GuardSquad*)self->squad, self);
    }
}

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
        RemoveGuardSquadMember((GuardSquad*)self->squad, self);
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

// g clamped to g_unitRange, 0 to 1.
static inline f32 LimitToUnitRange(f32 g)
{
    f32* range = &g_unitRange.lo;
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

// k times the vector at p, into dst (the quadword helpers' product).
static inline void StoreScaledQuadword(Vec4* dst, f32 k, u8* p)
{
    s128 t;
    StoreFloatAsQuadword((u128*)&t, k);
    s128 tv = t;
    s128 u;
    CopyQuadword((u128*)&u, p);
    StoreQuadword((u128*)dst, ScaleQuadword(tv, u));
}

// The agent's per-step motion: while following a clip's own motion it pushes along the clip's root
// motion; with a pitch it steers by the turn blend; during an arrival time it follows a Hermite
// curve; in state 16 it steers by the clip's progress; otherwise it takes the plain turning
// collider step.
void StepAgent(Agent* self, f32 dt)
{
    // Clip motion: push toward where the state clip's root motion puts the agent this step.
    if (self->followsClipMotion != 0) {
        Vec4 motion;
        Vec4 v;
        AnimationPlayer* ap = self->statePlayer;
        PositionCurve* src = ap->anim->movedTrack->pos;
        (**(AgentMotionFn**)src)(src, self, 0, 0, &motion, ap->time, ap->speed);
        Vu0::Q(v) = Vu0::DivX(Vu0::Add(Vu0::Vec::Of(motion), Vu0::Vec::Of(self->headingVelocity)), Vu0::Vec::Scalar(dt)).q;
        Vu0::Q(v) = Vu0::RotateMembers(self->headingMatrix, Vu0::Q(v));
        AddColliderForce(self, &v);
        TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnGain);
    // A flying agent: steer the velocity toward the heading, less the more it has to turn (and,
    // while chasing, the nearer the goal).
    } else if (self->usesPitch != 0) {
        Vec4 v;
        Mat3 m2;
        Mat3 m;
        f32 a = __builtin_fabsf(Arccosine(Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->rot.r[0]), Vu0::Q(self->headingMatrix.r[0])))));
        f32 k = LimitToUnitRange(g_agentTurnBlendCoefficients.c[0] + a * (g_agentTurnBlendCoefficients.c[1] + a * g_agentTurnBlendCoefficients.c[2]));
        if (self->state == AGENT_STATE_CHASE) {
            f32 d = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->snappedGoal), Vu0::Q(self->worldPos))));
            f32* coefficients = self->chaseTurnCoefficients;
            k = k * LimitToUnitRange(coefficients[0] + d * (coefficients[1] + d * coefficients[2]));
        }
        u128 s = Vu0::Scalar(-k);
        Vu0::Q(m.r[0]) = Vu0::MulX(Vu0::Q(self->worldRot.r[0]), s);
        Vu0::Q(m.r[1]) = Vu0::MulX(Vu0::Q(self->worldRot.r[1]), s);
        Vu0::Q(m.r[2]) = Vu0::MulX(Vu0::Q(self->worldRot.r[2]), s);
        CopyBytes(&m2, &m, 0x30);
        Vu0::Q(v) = Vu0::Rotate(m2, Vu0::Q(self->headingVelocity));
        SteerColliderTowardPosition(self, 0, 0, &v, (f32*)self->velocitySpring, dt);
        TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnGain);
    // A leap in flight: follow the Hermite curve to the landing point.
    } else if (g_gameClock.time < *(f32*)&self->arrivalTime) {
        Vec4 hermitePos;
        Vec4 hermiteVelocity;
        Vec4 v;
        f32 left = *(f32*)&self->arrivalTime - g_gameClock.time;
        EvaluateHermiteVectorSegment(left, left <? dt, 1.0f, &self->pos, &self->velocity, &self->hermiteEnd, &self->hermiteEndVelocity, &hermitePos, &hermiteVelocity, 0);
        Vu0::Q(v) = Vu0::DivX(Vu0::Sub(Vu0::Q(hermiteVelocity), Vu0::Q(self->velocity)), Vu0::Scalar(dt));
        ClampVectorLength(&v, &v, 20000.0f);
        AddColliderForce(self, &v);
        TurnColliderTowardRotation(self, dt, &self->headingMatrix, &self->turnGain);
    // Hurt: steer back toward the heading, harder as the hurt clip plays on, with gravity.
    } else if (self->state == AGENT_STATE_HURT && self->hurtSteers != 0) {
        Vec4 ratesB;
        Vec4 ratesA;
        f32 x;
        AnimationPlayer* ap = self->statePlayer;
        if (ap != 0) {
            x = ap->time / ap->anim->length;
        } else {
            x = 1.0f;
        }
        f32 k = LimitToUnitRange(g_agentSteerBlendCoefficients.c[0] + x * (g_agentSteerBlendCoefficients.c[1] + x * g_agentSteerBlendCoefficients.c[2]));
        StoreScaledQuadword(&ratesA, k, (u8*)&g_agentSteerRatesA);
        StoreScaledQuadword(&ratesB, k, (u8*)&g_agentSteerRatesB);
        SteerColliderTowardRotation(self, &self->headingMatrix, (f32*)&ratesA, (Vec4*)&g_zeroVector, (f32*)&ratesB, dt);
        AddColliderForce(self, &self->gravity);
    } else {
        StepTurningCollider(self, dt);
    }
}

// The angle in radians, wrapped, from the agent's facing to the direction of its target (0 without
// one).
f32 ComputeAgentTargetBearing(Agent* self)
{
    PlacedObject* other = (PlacedObject*)self->desc08()->selectTarget(self);
    if (other == 0) {
        return 0.0f;
    }
    Vec4 d;
    Vu0::Q(d) = Vu0::Sub(Vu0::Q(other->worldPos), Vu0::Q(self->worldPos));
    f32 a = ArctangentOfRatio(d.y, d.x);
    return WrapAngle(a - ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x));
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
        s32 v = self->desc08()->chooseState(self);
        if (v == self->state) break;
        ChangeAgentState(self, v, 0);
    }
}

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

// Sets the agent's heading matrix to a times b.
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
    // Pick the secondary target again, then the decoy: while the squad is not alerted a guard that
    // can see the player's attached decoy takes it as its target.
    if (self->repicksSecondaryTarget != 0) {
        PickAgentSecondaryTarget(self);
    }
    void* held = self->decoyTarget;
    if (held == 0) {
        if (((AgentLinks*)self->squad)->state != AGENT_SQUAD_STATE_ALERTED) {
            Player* target = (Player*)self->desc08()->selectTarget(self);
            if (target != 0 && target == g_player) {
                if (target->decoy != 0 && IsObjectAttached(target->decoy) != 0) {
                    SetAgentDecoyTarget(self, g_player->decoy);
                    if (self->desc08()->canSeeTarget(self) == 0) {
                        SetAgentDecoyTarget(self, 0);
                    } else {
                        for (s32 i = 0; i < ((AgentLinks*)self->squad)->count; i++) {
                            if (((AgentLinks*)self->squad)->found[i] != self) {
                                SetAgentDecoyTarget(self, g_player->decoy);
                            }
                        }
                    }
                }
            }
        }
    } else if (IsObjectAttached((Collider*)held) == 0 || ((AgentLinks*)self->squad)->state != AGENT_SQUAD_STATE_ALERTED) {
        SetAgentDecoyTarget(self, 0);
    }
    // On landing while the loop-back is armed, restart the clip (slot 100).
    if (self->loopBackArmed != 0 && FindColliderFloorContact(self, 0, 0) != 0) {
        ((void (*)(Agent*))((void**)self->desc)[100])(self);
    }
    ApplyPendingAgentChanges(self);
    SettleAgentState(self);
    // The heading velocity: the state clip's root motion, reversed, or none.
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
    // Goal and state methods, the squad's turn and the attack hits.
    self->desc08()->updateGoal(self, 0);
    ((void (*)(Agent*))self->desc08()->updateState)(self);
    if (self->squad != 0) {
        QueueGuardSquadUpdate((GuardSquad*)self->squad);
    }
    DeliverAgentAttackHits(self);
    // Stand on the floor: tilt the heading's turn onto the floor normal (straight up off the
    // ground).
    if (self->alignsToFloor != 0) {
        BodyContact* floor = (BodyContact*)FindColliderFloorContact(self, 0, &kind);
        if (floor != 0) {
            Vec4 scale;
            u128 k = Vu0::FromFloatAt(g_contactSideSigns[kind]);
            Vu0::Q(push) = Vu0::MulX(Vu0::Q(floor->normal), k);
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

// Chooses the guard's next state from its own, its squad's and the clock: a due taunt comes first;
// otherwise a calm squad sends it back to its patrol, a searching one to its search spot and an
// alerted one to notice the target and chase it, each after the guard's own delay. Gives back
// the current state when nothing changes.
s32 ChooseAgentState(Agent* self)
{
    s32 s = self->state;
    s32 m = GetGuardSquadState(self);

    // A due taunt overrides everything but defeat and hurt.
    if (self->tauntTime < g_gameClock.time) {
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
            if (self->alertReactTime < g_gameClock.time) {
                s = AGENT_STATE_GO_TO_SEARCH;
            }
            break;
        case AGENT_SQUAD_STATE_CALM:
            // Calm: idle without a patrol clip or while the patrol is paused (flag bits 30 and 31).
            if (self->mainPlayer != 0) {
                if ((self->flags & 0xC0000000) == 0x40000000) {
                    s = AGENT_STATE_IDLE;
                }
            } else {
                s = AGENT_STATE_IDLE;
            }
            break;
        case AGENT_SQUAD_STATE_ALERTED:
            if (self->alertReactTime < g_gameClock.time) {
                s = AGENT_STATE_NOTICE;
            }
            break;
        }
        break;
    case AGENT_STATE_IDLE:
        switch (m) {
        case AGENT_SQUAD_STATE_SEARCHING:
            if (self->alertReactTime < g_gameClock.time) {
                s = AGENT_STATE_GO_TO_SEARCH;
            }
            break;
        case AGENT_SQUAD_STATE_CALM:
            // Calm: back to the patrol once it is no longer paused.
            if (self->mainPlayer != 0) {
                if ((self->flags & 0xC0000000) == 0) {
                    s = AGENT_STATE_PATROL;
                }
            }
            break;
        case AGENT_SQUAD_STATE_ALERTED:
            if (self->alertReactTime < g_gameClock.time) {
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
            if (self->alertReactTime < g_gameClock.time) {
                s = AGENT_STATE_GO_TO_SEARCH;
            }
            break;
        case AGENT_SQUAD_STATE_ALERTED:
            if (self->alertReactTime < g_gameClock.time) {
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
            if (self->searchEndTime < g_gameClock.time) {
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
            if (self->alertReactTime < g_gameClock.time) {
                s = AGENT_STATE_GO_TO_SEARCH;
            }
            break;
        case AGENT_SQUAD_STATE_ALERTED:
            if (self->alertReactTime < g_gameClock.time) {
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
            if (self->alertReactTime < g_gameClock.time) {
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
        // Chase: face the target at the path's end or when the clip ends, attack when in reach.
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
                    if (self->desc08()->canAttackTarget(self) != 0) {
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
        // Face the target: attack when in reach, chase again once the path is gone.
        if (m < 0) {
            break;
        }
        if (m < AGENT_SQUAD_STATE_ALERTED) {
            goto c83D0;
        } else if (m == AGENT_SQUAD_STATE_ALERTED) {
            if (self->stateClips[AGENT_STATE_ATTACK].obj != 0) {
                if (self->desc08()->canAttackTarget(self) != 0) {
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
// The squad is no longer alerted: give the target up once the lose-target delay has run out.
c83D0:
        if (self->loseTargetTime < g_gameClock.time) {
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

// Filter of the agent's path search: refuses an object with flag bit 43 (unless it can be pushed)
// and one of kinds 5, 0x40 or 0x41, and accepts the rest.
s32 IsAgentPathBlocker(void* context, Collider* self)
{
    if ((self->colliderFlags & (1ULL << 43)) != 0) {
        if ((self->desc->flags & 0x80) == 0)
            return 0;
        if (self->pushFactor == 0.0f)
            return 0;
    }
    if (IsObjectOfKind(self->root, 5) != 0 || IsObjectOfKind(self->root, 0x40) != 0 || IsObjectOfKind(self->root, 0x41) != 0)
        return 0;
    return 1;
}

// Whether two points are within reach of each other in the ground plane (x and y).
static inline s32 IsNearPoint(Vu0::Vec a, Vu0::Vec b, f32 reach)
{
    return Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(a, b), Vu0::Sub(a, b)))) < reach;
}

// The game clock's time (its second word), read through the clock's address.
static inline f32 ClockTime(const GameClock* clock) { return clock->time; }

// Builds the agent's path to its snapped goal point (not again within the retry delay of the last
// build). With leapActive set it makes a two-point path whose end is limited to leapSpan from the
// agent and set on the floor below; otherwise it asks its path graph for up to 16 points, falling
// back to the straight two-point path. It resets pathIndex and stamps the time.
void BuildAgentPath(Agent* self)
{
    if (self->pathValid != 0) {
        if (!(g_agentPathRetryDelay[0] < ClockTime(&g_gameClock) - self->pathBuiltTime)) return;
    }
    // A leaping agent: the end of a leap of at most leapSpan toward the goal, snapped to the path
    // graph and moved out further when it lands too near.
    if (self->leapActive != 0) {
        self->pathCount = 2;
        u128 pos = Vu0::Q(self->worldPos);
        Vu0::Q(self->pathPoints[0]) = pos;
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
        while (IsNearPoint(Vu0::Vec::Of(c), Vu0::Vec::Of(self->worldPos), reach)) {
            f32 next = maxLen + 100.0f;
            maxLen = next <? len;
            f32 t = maxLen / len;
            Vu0::Q(c) = Vu0::MulXSum(Vu0::Q(self->snappedGoal), Vu0::Scalar(t), Vu0::Q(self->worldPos), Vu0::Scalar(1.0f - t));
            SnapPointToOwnerGraph(self->pathGraph, &c, &c);
        }
        // Drop the landing point onto the floor below it (within 500 up or down), at the agent's
        // foot height.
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
        self->pathPoints[1] = c;
    } else {
        // A walking agent: the path graph's route to the goal, or a straight line.
        self->pathCount = 0;
        if (self->pathGraph != 0) {
            self->pathCount = FindOwnerGraphPath(self->pathGraph, &self->worldPos, &self->snappedGoal, 0x10, self->pathPoints);
        }
        if (self->pathCount == 0) {
            self->pathCount = 2;
            self->pathPoints[0] = self->worldPos;
            self->pathPoints[1] = self->snappedGoal;
        }
    }
    self->pathIndex = 0;
    self->pathValid = 1;
    self->pathBuiltTime = ClockTime(&g_gameClock);
}

// v clamped to the range r[0] to r[1].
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
    ((void (*)(Agent*))self->desc08()->buildPath)(self);
    // Skip the path points already within reach.
    for (;;) {
        if (!(self->pathIndex < self->pathCount)) break;
        s32 i = self->pathIndex;
        u128 d = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->pathPoints[i]));
        s32 far = g_agentFacingFarDistance < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
        if (far) break;
        self->pathIndex = i + 1;
    }
    Vec4 dir;
    if (self->pathIndex < self->pathCount) {
        Vu0::Set(dir, Vu0::Sub(Vu0::Q(self->pathPoints[self->pathIndex]), Vu0::Q(self->worldPos)));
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
    // A flying agent pitches toward the goal: more the further and higher it is (the alert states
    // aim higher by pitchAimLift).
    if (self->usesPitch == 0) {
        pitch = 0.0f;
    } else {
        u128 e = Vu0::Sub(Vu0::Q(self->snappedGoal), Vu0::Q(self->worldPos));
        f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(e, e)));
        f32 dz = self->snappedGoal.z - self->worldPos.z;
        switch (self->state) {
        case AGENT_STATE_GO_TO_SEARCH: case AGENT_STATE_SEARCH: case AGENT_STATE_NOTICE: case AGENT_STATE_TAUNT:
        case AGENT_STATE_CHASE: case AGENT_STATE_FACE_TARGET: case AGENT_STATE_ATTACK: case 15:
            dz += self->pitchAimLift;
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
    ConvertOffsetToSpherical(&self->goalPoint, &self->worldPos, &x, &y, 0);
    SetAgentFacingAngles(self, x, y);
}

// Keeps the agent's goal point for its state: states 7, 10, 12, 13 and 14 aim at the position of
// its target (method 0x62), and on flag, state 4 aims at the nearest point on the main clip's path
// (or its own point when it has no clip) and state 5 at its place position.
void UpdateAgentGoal(Agent* self, s32 flag)
{
    Vec4 goal;
    switch (self->state) {
    case AGENT_STATE_NOTICE:
    case AGENT_STATE_TAUNT:
    case AGENT_STATE_CHASE:
    case AGENT_STATE_FACE_TARGET:
    case AGENT_STATE_ATTACK: {
        PlacedObject* target = (PlacedObject*)self->desc08()->selectTarget(self);
        if (target != 0) SetAgentGoalPoint(self, &target->worldPos);
        break;
    }
    case AGENT_STATE_RETURN:
        if (flag != 0) {
            // Return to the patrol clip's path, at its nearest point or where the patrol was left;
            // without a patrol, to the starting point.
            if (self->mainClip != 0) {
                switch (self->resumeKind) {
                case 0:
                    FindNearestAnimationPathTime((Animation*)self->mainClip, self, self->savedClipTime, &self->worldPos, &self->resumeTime, &goal, 0);
                    break;
                case 1: {
                    self->resumeTime = self->savedClipTime;
                    PoseSource* mover = FindEntryByObjectId((BlendAnimationView*)self->mainClip, self)->mover;
                    mover->vtbl[0](mover, self, self->resumeTime, 1.0f, 0, &goal, 0);
                    break;
                }
                }
                self->savedClipSpeed = 1.0f;
            } else {
                goal = self->initialPos;
            }
            SetAgentGoalPoint(self, &goal);
        }
        break;
    case AGENT_STATE_GO_TO_SEARCH:
        if (flag != 0) SetAgentGoalPoint(self, &self->searchSpot);
        break;
    }
}

// Writes 1 to *out when the path is valid and the agent is within the last two points, else 0.
void IsAgentNearPathEnd(Agent* self, s32* out) { if (self->pathValid && self->pathIndex >= self->pathCount - 2) { *out = 1; return; } *out = 0; }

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
            node->positionMode = 5;
        }
        if ((void*)node == self->orientationAttachment) {
            node->rotationMode = 5;
        }
    }
}

// The per-frame facing of the agent by state: states 1 and 2 take it from the animation's motion
// when an attachment drives it, state 3 from the animation's steering heading, states 4, 5 and 12
// face along the path and states 7, 10, 13 and 14 face the goal point.
void UpdateAgentState(Agent* self)
{
    self->desc08()->selectTarget(self);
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

// Moves the agent to a new state: clears the change-request bit, calls the leave and enter slots
// (0x5B, 0x5C) around storing the state and its game clock time, and raises script event 15 with
// the old and new state.
void ChangeAgentState(Agent* self, s32 state, void* context)
{
    self->requestBits &= -2;
    if (self->state == state) return;
    s32 old = self->state;
    self->desc08()->leaveState(self, state, context);
    self->state = state;
    self->stateTime = g_gameClock.time;
    self->desc08()->enterState(self, old, context);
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

// Cleans up when the agent leaves its state: remembers the clip's phase, clears the clip-motion,
// facing, state-lock and loop-back flags and runs method 3 on the mesh key objects. Per state it
// then stops the main player (1), hands the state object back (3), sets the retarget time (14),
// re-enables contacts (11, 16) or clears a deadline (8). The state player is stopped last.
void LeaveAgentState(Agent* self, s32 mode)
{
    s32 i;
    // Remember how far the state clip got, so a related clip can resume there.
    if (self->statePlayer != 0) {
        self->lastClipPhase = self->statePlayer->time / self->statePlayer->anim->length;
    }
    self->followsClipMotion = 0;
    self->facingLocked = 0;
    self->stateLocked = 0;
    self->loopBackArmed = 0;
    for (i = 0; i < self->attackPartCount; i++) {
        ((BaseObject*)self->attackParts[i].obj)->desc->removeFromParent((BaseObject*)self->attackParts[i].obj);
    }
    switch (self->state) {
    case AGENT_STATE_PATROL:
        // Patrol: remember the patrol clip's time and speed for the return.
        if (self->mainPlayer != 0 && mode != 2) {
            self->savedClipTime = self->mainPlayer->time;
            self->savedClipSpeed = self->mainPlayer->speed;
            StopAnimationPlayer(self->mainPlayer);
            self->mainPlayer = 0;
        }
        break;
    case AGENT_STATE_PATROL_ACTION:
        // Patrol action: stop its animation and hand the object back.
        if (self->mainPlayer != 0) {
            StopAnimationPlayer(self->mainPlayer);
            self->mainPlayer = 0;
        }
        ((StateResetObject*)self->stateObject)->desc->removeListener(((StateResetObject*)self->stateObject), self);
        SetStateAndNotify(((StateResetObject*)self->stateObject), 0);
        self->stateObject = 0;
        if (mode == 1) {
            self->resumeTime = self->savedClipTime;
        }
        break;
    case AGENT_STATE_ATTACK:
        self->nextAttackTime = g_gameClock.time + RandomFloatInRange(self->attackCooldownMin, self->attackCooldownMax);
        break;
    case AGENT_STATE_DEFEATED:
        // Defeated, then revived: contacts on again, as after a hurt.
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

// Set-up on entering the agent's new state: follows the state's secondary clip as the mesh, does
// the per-state work (a main player in state 1, the coin drop, flag bit, fade-out and contact change
// in state 11, one hit used up in state 16, deadlines reset in 6, 7 and 10), then starts the
// state's clip on the state player at the remembered phase and faces along the path or at the goal.
void EnterAgentState(Agent* self, s32 evt, Animation* clipOverride)
{
    Animation* tgt;
    Animation* secondaryClip;

    // The state's clip (or the one given) and its secondary clip, which the agent's mesh follows.
    if (clipOverride != 0) {
        tgt = clipOverride;
    } else {
        tgt = (Animation*)self->stateClips[self->state].obj;
    }
    secondaryClip = (Animation*)self->secondaryClips[self->state].obj;
    if (secondaryClip == 0) {
        secondaryClip = ((Animation*)self->defaultSecondaryClip);
    }
    SetTurningColliderFollowedMesh(self, (Collider*)secondaryClip, 0);
    self->desc08()->updateGoal(self, 1);

    switch (self->state) {
    case AGENT_STATE_IDLE:
        // Idle: the paused patrol plays on at normal speed, or the agent faces its starting
        // heading.
        if (self->mainPlayer != 0) {
            SetAnimationPlayerSpeed(self->mainPlayer, 1.0f);
        } else {
            SetAgentFacingAngles(self, self->initialAngles.z, 0.0f);
        }
        break;
    case AGENT_STATE_PATROL_ACTION:
        // Patrol action: play the object's animation once the object is ready (state 2).
        if (((StateResetObject*)self->stateObject)->state == 2) {
            CreateAgentAnimationPlayer(self);
        }
        break;
    case AGENT_STATE_PATROL:
        // Patrol: play the patrol clip from where it was left.
        if (((Animation*)self->mainClip) != 0 && evt != 2) {
            Attachment* v;
            CreateAnimationPlayerWithoutPresetTargets(((Animation*)self->mainClip), self, self->resumeTime, self->savedClipSpeed, 1, &self->mainPlayer);
            v = FindPlayerAttachmentByOwner(self->mainPlayer, GetEffectiveObjectId(self));
            if ((void*)v == self->positionAttachment) {
                v->positionMode = 5;
            }
            if ((void*)v == self->orientationAttachment) {
                v->rotationMode = 5;
            }
        }
        break;
    case AGENT_STATE_DEFEATED: {
        Quad4 vec;
        s32 count;
        BaseObject** list;
        // Drop the coins, take the patrol's objects out of their groups, set the defeated flag, let
        // go of the target and fade out after the clip.
        TransformPointBetweenFrames(self, 0, (Vec4*)self->coinDropOffset, (Vec4*)&vec);
        DropRewardPickups(&g_assistController, &vec, self->coinDropCount, self->coinDropKeepsCountdowns);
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
        SetFlagTableBit(&g_flagTable, self->defeatedFlagIndex);
        if (((BaseObject*)self->target) != 0) {
            ((BaseObject*)self->target)->desc->removeListener(((BaseObject*)self->target), self);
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
        f32 phase;
        s32 mode;
        // The phase to start the clip at: idle's start phase (random when negative) on the first
        // state, else the last clip's phase when the new clip is the same or in the same clip
        // group, else 0.
        if (self->state == AGENT_STATE_IDLE && self->usesStartPhase != 0) {
            f32 fixedPhase = self->startPhase;
            phase = (0.0f <= fixedPhase) ? fixedPhase : RandomFloatInRange(0.0f, 1.0f);
        } else {
            Animation* cur = ((Animation*)self->lastClip);
            if (cur == 0) {
                phase = 0.0f;
            } else if (tgt == cur) {
                phase = self->lastClipPhase;
            } else {
                s32 i;
                phase = 0.0f;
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
                            phase = self->lastClipPhase;
                            break;
                        }
                    }
                }
            }
        }
        // Play the clip on the state player, bound to the binding object when there is one.
        mode = (phase != 0.0f) ? 3 : 1;
        if ((evt ^ 0xB) == 0) {
            mode |= 4;
        }
        if (self->bindingKey == -1 || self->bindingObject == 0) {
            CreateAnimationPlayerWithoutPresetTargets(tgt, self, phase * tgt->length, 1.0f, mode, &self->statePlayer);
        } else {
            CreateAnimationPlayer(tgt, self, 1, (TargetBinding*)&self->bindingKey, mode, &self->statePlayer, phase * tgt->length, 1.0f);
        }
        self->lastClip = tgt;
        self->lastClipPhase = 0.0f;
    }

    // Face the way the new state wants at once.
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
s32 GetGuardSquadState(Agent* self) { if (!self->squad) return AGENT_SQUAD_STATE_EMPTY; return ((GuardSquad*)self->squad)->state; }

// The agent's reaction to a hit on an object: ignored while requests are blocked or the object is
// in the target pool; otherwise the generic handler runs. When the hit counts, the agent turns away
// from the push, changes to state 16 (if it has hits left) or 11, tells its member group the hit
// point and direction and sends itself notification 0x17.
s32 HandleAgentObjectEvent(Agent* self, ObjectEvent* ev)
{
    SlotMessage msg;
    if (self->requestsBlocked != 0) {
        return 1;
    }
    if (self->projectilePool != 0 && (ev->source->desc->flags & 2) != 0 && IsObjectInPool(self->projectilePool, (Collider*)ev->source) != 0) {
        return 1;
    }
    s32 handled = HandleObjectEvent(self, ev);
    if (handled == 0 || (ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) == 0) {
        return handled;
    }
    // The hit counts: the extra clip that answers to the attack, if any, plays as the hurt or
    // defeat clip.
    void* key = 0;
    s32 i = self->extraClipCount;
    while (--i >= 0) {
        PendingAgentEntry* r = &self->extraClips[i];
        if (r->mask & ev->attackMask) {
            key = r->obj;
            break;
        }
    }
    if (self->turnsToPush != 0) {
        if (0.0001f < Vu0::ToFloat(Vu0::Length(Vu0::Q(ev->velocity)))) {
            self->facingLocked = 0;
            f32 heading = ArctangentOfRatio(-ev->velocity.y, -ev->velocity.x);
            f32 turn = WrapAngle(heading - self->heading);
            SetAgentFacingAngles(self, WrapAngle(self->heading + turn * self->pushTurnFraction), self->pitch);
            TurnColliderTowardHeading(self);
        }
    }
    ChangeAgentState(self, self->hitsLeft > 0 ? 16 : 11, key);
    // Tell the member group where the agent was hit and in which direction it is pushed.
    if (self->memberGroup != 0) {
        msg.kind = 6;
        Vu0::Q(msg.vb) = Vu0::Q(self->worldPos);
        msg.vb.z = ev->pos.z;
        if (ev->source != 0 && (ev->source->desc->flags & 1) != 0) {
            Vu0::Q(msg.va) = Vu0::DivX(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(ev->source->worldPos)), Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(ev->source->worldPos))));
        } else {
            Vu0::Set(msg.va, Vu0::NormalizeOrMoved(Vu0::Q(ev->velocity), Vu0::Q(g_unitXVector)));
        }
        self->memberGroup->desc->receiveMessage(self->memberGroup, &msg);
    }
    ((HitNotice*)&msg)->receiver = self;
    ((HitNotice*)&msg)->source = ev->source;
    self->desc->sendNotification(self, 0x17, &msg);
    return handled;
}

// Slot 76 of the agent: refuses (0) when slot 75 refuses the kind; otherwise builds an event from
// the request (its source, an attack kind from the request's kind, the agent as target at its
// position) and returns whether an object takes it.
s32 ApplyHitToAgent(Agent* self, HitRequest* req)
{
    ObjectEvent f;

    if (self->desc05()->isImmuneToHit(self, req->kind) != 0) return 0;
    FillMemory(&f, 0, 0x40);
    f.source = (PlacedObject*)req->source;
    f.target = self;
    if (req->kind == HIT_KIND_SINK) {
        f.attackMask = req->kind;
    } else if (f.source == 0) {
        f.attackMask = ATTACK_KIND_CANE;
    } else if (f.source->desc->flags & 0x20) {
        f.attackMask = ATTACK_KIND_PROJECTILE;
    } else {
        f.attackMask = ATTACK_KIND_CANE;
    }
    f.pos = self->worldPos;
    return DeliverObjectEvent(&f, 0, 0) != 0;
}

// Slot 75 of the agent: true while the agent's requests are blocked.
s32 IsAgentImmuneToHit(Agent* self, s32 kind) { return self->requestsBlocked != 0; }

// Acts on the agent's request bits: bit 1 ends the state player (once defeated it parks it at its
// end instead), bit 0 changes to the requested state.
void ApplyPendingAgentChanges(Agent* self)
{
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

// Starts a leap to the next path point (or the last): works out the flight time from the distance
// (over leapSpan, clamped to leapFractionRange, times leapDuration) and the launch velocity that
// lands there under gravity, sets the arrival time, faces the direction of travel (reversed when
// leapSpan is negative)
// and keeps the end and velocity as the Hermite curve StepAgent follows.
void SteerAgentAlongPath(Agent* self)
{
    // The flight time grows with the distance; the launch velocity lands there under gravity.
    s32 last = self->pathCount - 1;
    s32 n = self->pathIndex;
    n = (n < last) ? n : last;
    Vec4 target;
    Vu0::Q(target) = Vu0::Q(self->pathPoints[n]);
    Vec4 d;
    Vu0::Q(d) = Vu0::Sub(Vu0::Q(target), Vu0::Q(self->worldPos));
    f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(d), Vu0::Q(d))));
    f32 t = ClampToRange((ValueRange*)&self->leapFractionRange, dist / __builtin_fabsf(self->leapSpan));
    f32 time = t * self->leapDuration;
    Vec4 vel;
    Vu0::Q(vel) = Vu0::MulXSum(Vu0::Q(d), Vu0::Scalar(1.0f / time), Vu0::Q(self->gravity), Vu0::Scalar(time * -0.5f));
    self->desc02()->setVelocity(self, &vel);
    *(f32*)&self->arrivalTime = g_gameClock.time + time;
    f32 speed = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(d), Vu0::Q(d))));
    self->hermiteEnd = target;
    u128 pos = Vu0::MulAddX(Vu0::Q(vel), Vu0::Q(self->gravity), Vu0::Scalar(time));
    Vu0::Q(self->hermiteEndVelocity) = pos;
    // Face the direction of travel and take the heading velocity from the launch.
    if (1.0f < speed) {
        f32 ang = ArctangentOfRatio(d.y, d.x);
        if (self->leapSpan < 0.0f) ang += 3.14159265f;
        SetAgentFacingAngles(self, ang, 0.0f);
        Vec4 negativeOne;
        u128 s = Vu0::FromFloat(-1.0f);
        u128 r = Vu0::RotateTransposed(self->headingMatrix, Vu0::MulX(Vu0::Q(vel), s));
        Vu0::Q(negativeOne) = s;
        Vu0::Q(self->headingVelocity) = r;
    } else {
        self->headingVelocity = g_zeroVector;
    }
}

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
    if (!IsObjectInPool(self->projectilePool, other))
        goto ret0;
ret1:
    return 1;
ret0:
    return 0;
}

// The agent's message handler, after the switched collider's: kind 5 (an animation player ended)
// ends the state clip or clears the main clip, 0x15 and 0x16 take a state object in and out of
// state 3, 0x13 is an animation marker (codes set the motion, path, facing, lock and block flags),
// 0xA (a contact began) restarts a looping leap clip on landing, and 0x17 (the target was hit)
// sets the taunt time by how many agents are nearer.
void HandleAgentNotification(Agent* self, s32 kind, AgentNotification* msg)
{
    HandleSwitchedColliderNotification(self, kind, msg);
    switch (kind) {
    // An animation player ended: the state clip's end is acted on at the next update.
    case 5:
        if ((void*)msg == self->statePlayer) {
            self->requestBits |= 2;
        } else if ((void*)msg == self->mainPlayer) {
            SetAgentMainClip(self, 0);
        }
        break;
    // The patrol reached an object with an action: take it and switch to the patrol action. The
    // squad's first such group gets state 1, the others 2 [inference: one group acts at a time].
    case 0x15: {
        if (msg->source != self->mainPlayer) {
            break;
        }
        StateResetObject* resetObject = (StateResetObject*)msg->obj;
        self->stateObject = resetObject;
        resetObject->desc->addListener(resetObject, self);
        self->requestBits |= 1;
        self->requestedState = AGENT_STATE_PATROL_ACTION;
        s32 state;
        s32 id = ((StateResetObject*)self->stateObject)->groupId;
        GuardSquad* keeper;
        if (id != -1 && (keeper = (GuardSquad*)self->squad) != 0) {
            if (keeper->selectedId == -1) {
                keeper->selectedId = id;
            }
            state = ((GuardSquad*)self->squad)->selectedId == ((StateResetObject*)self->stateObject)->groupId ? 1 : 2;
        } else {
            state = 2;
        }
        SetStateAndNotify((StateResetObject*)self->stateObject, state);
        break;
    }
    // The action object changed state: 2 starts its animation, 0 sends the guard back to its
    // patrol.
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
    // A marker of the state clip.
    case 0x13: {
        AnimationPlayer* player = (AnimationPlayer*)msg->source;
        Animation* anim = player->anim;
        if (player != self->statePlayer) {
            break;
        }
        switch (msg->code) {
        // Take the clip's root motion here as the agent's velocity.
        case 0x138:
            if (anim->movedTrack == 0) {
                break;
            }
        slope: {
            Vec4 v;
            Vec4 negativeOne;
            PositionCurve* c = anim->movedTrack->pos;
            c->vt->eval(c, self, msg->time, player->speed, 0, 0, &v);
            u128 s = Vu0::FromFloat(-1.0f);
            Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(v), s);
            Vu0::Q(v) = Vu0::Rotate(self->headingMatrix, Vu0::Q(v));
            Vu0::Q(negativeOne) = s;
            self->desc02()->setVelocity(self, &v);
            break;
        }
        // Follow the clip's own motion until marker 0x1A7.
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
        // A leap begins: its span and duration come from the clip's take-off (0x1AE) and landing
        // (0x1B0, else 0x1B1) markers.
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
            Vec4 leapStart;
            Vec4 leapEnd;
            f32 zero = 0.0f;
            anim->movedTrack->pos->vt->eval(anim->movedTrack->pos, self, from->time.f, zero, 0, &leapStart, 0);
            anim->movedTrack->pos->vt->eval(anim->movedTrack->pos, self, end->time.f, zero, 0, &leapEnd, 0);
            self->leapSpan = leapEnd.x - leapStart.x;
            self->leapDuration = (end->time.f - from->time.f) / anim->speedScale;
            break;
        }
        case 0x1AD:
            self->leapActive = 0;
            break;
        // Take-off: launch toward the next path point.
        case 0x1AE:
            ((AgentSlotFn)self->desc08()->steerAlongPath)(self);
            break;
        // Arm the loop back: the clip loops (0x1B1 back to 0x1B0) until the agent lands.
        case 0x1AF:
            self->loopBackArmed = 1;
            break;
        case 0x1B1:
            if (self->loopBackArmed != 0) {
                AnimEvent* e = FindAnimationMarkerEvent(anim, 0x1B0);
                f32 t = e != 0 ? e->time.f : msg->time;
                SeekAnimationPlayer(self->statePlayer, 0, t, e != 0 ? 1.0f : 0.0f);
            }
            break;
        // The state lock, the facing lock and the hit immunity, each on and off.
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
        // Fire the next object of the projectile pool at the target.
        case 0x1A5: {
            ObjectPool* g = self->projectilePool;
            if (g != 0) {
                if (g->targetId == -1) {
                    g->target.frameObject = (PlacedObject*)self->desc08()->selectTarget(self);
                }
                LaunchChosenPoolObject(self->projectilePool, 1);
            }
            break;
        }
        }
        break;
    }
    // A contact began while the loop back is armed: the leap has landed, restart the clip.
    case 0xA:
        if (msg->obj == self && self->loopBackArmed != 0) {
            ((AgentSlotFn)self->desc08()->restartClip)(self);
        }
        break;
    // The target was hit on the guards' side: the guards nearer to it taunt sooner, the nearest
    // after tauntDelayMin, the others spread up to tauntDelayMax.
    case 0x17: {
        Collider* mine = (((Collider*)msg->source)->desc->flags & 2) ? (Collider*)msg->source : 0;
        Collider* other = (((Collider*)msg->obj)->desc->flags & 2) ? (Collider*)msg->obj : 0;
        if (TestAgentTargetContact(self, (s32)mine, other) == 0) {
            break;
        }
        Collider* found[32];
        f32 dist = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(mine->worldPos))));
        s32 count = 0;
        s32 nearer = 0;
        s32 n = GatherObjectsById(self->world, 5, 8, 0, 0x20, found);
        for (s32 i = 0; i < n; i++) {
            Agent* mate = (Agent*)found[i];
            if (mate == self) {
                continue;
            }
            if (TestAgentTargetContact(mate, (s32)mine, other) == 0) {
                continue;
            }
            count++;
            s32 closer = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(mate->worldPos), Vu0::Q(mine->worldPos)))) < dist;
            nearer += closer;
        }
        if (nearer == 0) {
            self->tauntTime = g_gameClock.time + *(f32*)&self->tauntDelayMin;
        } else {
            f32 r = RandomFloatInRange((f32)(nearer - 1) / (f32)count, (f32)nearer / (f32)count);
            self->tauntTime = g_gameClock.time + (1.0f - r) * *(f32*)&self->tauntDelayMin + r * self->tauntDelayMax;
        }
        break;
    }
    }
}

// Slot 0x170 of the agent: always 2, the answer AreGuardSquadMembersDoneSearching takes as an immediate yes.
s32 AnswerAgentSearchPoll(void)
{
    return 2;
}

// g clamped to lo to hi.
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
    SwitchedCollider* target = (SwitchedCollider*)self->desc08()->selectTarget(self);
    if (target == 0) {
        return 0;
    }
    if ((target->desc->flags & 8) != 0) {
        if (target->desc05()->getHitPhase(target) != 0) {
            return 0;
        }
    }
    // In range, and facing it closely enough: the angle allowed widens up close.
    f32 dist = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(target->worldPos))));
    if (IsInsideRange((ValueRange*)&self->attackRangeMin, dist) == 0) {
        return 0;
    }
    f32 bearing = __builtin_fabsf(ComputeAgentTargetBearing(self));
    f32 g = g_agentTargetRangeCoefficients.c[0] + dist * (g_agentTargetRangeCoefficients.c[1] + dist * g_agentTargetRangeCoefficients.c[2]);
    g = Limit(g, g_unitRange.lo, g_unitRange.hi);
    if (self->attackAngleLimit < g * bearing) {
        return 0;
    }
    if (g_gameClock.time < self->nextAttackTime) {
        return 0;
    }
    if (self->projectilePool != 0 && HasObjectPoolChoice(self->projectilePool) == 0) {
        return 0;
    }
    return 1;
}

// The agent's draw method: the turning collider's.
void DrawAgent(Agent* self, void* camera, void* matrix)
{
    DrawTurningCollider(self, camera, matrix);
}

// True for a valid clip slot index (0 to 16).
s32 IsAgentSlotIndex(s32 index)
{
    return (u32)index < 17;
}

// Script built-in: stores a state clip's id for ResolveAgentClips to look up.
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

// The animation object of a state clip slot (0 for a bad index).
void* GetAgentStateClip(Agent* self, s32 index)
{
    if (IsAgentSlotIndex(index) == 0)
        return 0;
    return self->stateClips[index].obj;
}

// Adds an extra clip (a hit mask and a clip id) to the agent's list of at most 4; ResolveAgentClips
// resolves the ids.
void AddAgentExtraClip(Agent* self, s32 mask, s32 id)
{
    s32 n = self->extraClipCount;
    if ((u32)n < 4) {
        self->extraClipCount = n + 1;
        PendingAgentEntry* entry = &self->extraClips[n];
        entry->mask = mask;
        entry->id = id;
    }
}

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

// Script built-in: stores a secondary clip's id for ResolveAgentSecondaryClips to look up.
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
    void* chosen;
    if (self->decoyTarget != 0) {
        chosen = self->decoyTarget;
    } else if (self->hasSecondaryTarget != 0) {
        chosen = self->secondaryTarget;
    } else {
        chosen = GetActiveSwitchedCollider();
    }
    void* active = GetActiveSwitchedCollider();
    if (active != 0 && active == chosen) {
        s32 hitPhase = ((SwitchedCollider*)chosen)->desc05()->getHitPhase((SwitchedCollider*)chosen);
        chosen = (hitPhase == 2) ? 0 : chosen;
    }
    void* current = self->target;
    if (chosen == current) {
        return chosen;
    }
    if (current != 0) {
        ((BaseObject*)current)->desc->removeListener((BaseObject*)current, self);
    }
    if (chosen != 0) {
        ((BaseObject*)chosen)->desc->addListener((BaseObject*)chosen, self);
    }
    self->target = chosen;
    return chosen;
}

// Writes the agent's current target (slot 98) to *out.
void StoreAgentTarget(Agent* self, s32* out)
{
    *out = (s32)self->desc08()->selectTarget(self);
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
    // Lead each position by its horizontal velocity over g_agentLeadTime.
    s32 n = GatherObjectsByMode(self->world, 5, self->secondaryTargetKey, 0, 0x20, found);
    PlacedObject* pick = 0;
    f32 best = 3.40282347e+38f;
    vel = self->velocity;
    vel.z = 0.0f;
    Vu0::Vec k;
    k.q = Vu0::FromFloatAt(g_agentLeadTime);
    *(Vu0::Vec*)&lead = k;
    Vu0::Q(here) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(vel), Vu0::Q(lead));
    for (s32 i = 0; i < n; i++) {
        PlacedObject* candidate = found[i];
        vel = candidate->velocity;
        vel.z = 0.0f;
        Vu0::Q(there) = Vu0::MulAddX(Vu0::Q(candidate->pos), Vu0::Q(vel), k.q);
        *(Vu0::Vec*)&lead = k;
        u128 delta = Vu0::Sub(Vu0::Q(here), Vu0::Q(there));
        f32 d = Vu0::ToFloat(Vu0::Dot(delta, delta));
        if (candidate == self->secondaryTarget) {
            d *= 0.5f;
        }
        if (d < best) {
            best = d;
            pick = candidate;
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
        if (((s32 (*)(Agent*, void*, s32))self->desc06()->isGroundContact)(self, out, end) != 0) {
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

// Script built-in: hands a state trigger to the agent's squad.
void AddAgentStateTrigger(Agent* self, StateTrigger* value)
{
    AddGuardSquadStateTrigger((GuardSquad*)self->squad, value);
}

// Adds a group of four clip ids (at most 8 groups); EnterAgentState looks for the old and new clip
// in one group to carry a blend over.
void AddAgentClipGroup(Agent* self, s32 a, s32 b, s32 c, s32 d) { if ((u32)self->clipGroupCount < 8) { AgentClipGroup* e = &self->clipGroups[self->clipGroupCount]; self->clipGroupCount++; e->ids[0] = a; e->ids[1] = b; e->ids[2] = c; e->ids[3] = d; } }

// The agent's collision callback: adds a probe contact unless contacts are disabled and, for its
// own target (or a parentless object of kind 0x4C), adds the mesh contacts between each attached
// mesh key object and the other collider into hitContacts, which DeliverAgentAttackHits reads.
void CollideAgentWithObject(Agent* self, Collider* other, s32 faceCount, FaceRef* faces, u8* contactContext, void* probeOut)
{
    if (self->contactsDisabled == 0) {
        AddTurningColliderProbeContact(self, other, contactContext, probeOut);
    }
    if (other != self->desc08()->selectTarget(self)) {
        if (other->parent != 0) {
            return;
        }
        if (IsObjectOfKind(other, 0x4C) == 0) {
            return;
        }
    }
    for (s32 i = 0; i < self->attackPartCount; i++) {
        AgentMeshKey* key = &self->attackParts[i];
        if (IsObjectAttached((Collider*)key->obj) != 0) {
            if (other->colliderFlags & 0x10000000000ULL) {
                AddMeshContacts(other, other->sphereRadius, &other->worldPos, (Collider*)key->obj,
                              ((Collider*)key->obj)->tree.count,
                              (FaceRef*)((Collider*)key->obj)->tree.nodes, 0, (PooledContact**)&self->attackContacts);
            } else if (faces != 0) {
                CreateMeshPairContacts((Collider*)key->obj, other, faceCount, faces, contactContext, (PooledContact**)&self->attackContacts);
            }
        }
    }
}

// Gives the other object the agent's launch velocity (launchVelocity) and, when it is the player,
// puts the player into state 4 with 0x2B.
void LaunchObjectWithAgentVelocity(Agent* self, PlacedObject* other)
{
    other->desc02()->setVelocity(other, &self->launchVelocity);
    if (IsObjectOfKind(other, 7) != 0) {
        SetPlayerState((Player*)other, 4, 0x2B);
    }
}

// The event an agent's contact sends: the agent, the part it touched as target and where the
// agent is.
inline void InitAgentContactEvent(ObjectEvent* ev, Agent* self, Collider* part)
{
    FillMemory(ev, 0, 0x40);
    ev->pos = self->worldPos;
    ev->target = part;
    ev->source = self;
}

// Acts on the contacts CollideAgentWithObject gathered: for the first contact one of its mesh key
// objects makes with another object, it sends that object a hit request (for a launch it sets
// launchVelocity, boosted and clamped from the part's motion) or else sends it a cane event, then frees
// the contacts. Skipped briefly after the player has just attacked this agent.
void DeliverAgentAttackHits(Agent* self)
{
    void* target = self->desc08()->selectTarget(self);
    if (target == 0) {
        return;
    }
    if (self->contactsDisabled == 0) {
        BodyContact* head = self->attackContacts;
        if (head == 0) {
            goto out;
        }
        // Spare the player for a quarter second after it starts a cane attack, a dive or a
        // sub-state 7 or 8 aimed at this guard, so a trade of blows goes to the player.
        Player* p = g_player;
        if (target == p || target == self->decoyTarget) {
            if (self->sparePlayerContacts == 0) {
                void* h = p->aimTarget;
                if (h != 0) {
                    h = ((BaseObject*)h)->parent;
                    if (h != 0 && ((PlacedObject*)h)->root == self) {
                        switch (p->caneMode) {
                        case PLAYER_CANE_MODE_ATTACK_A:
                        case PLAYER_CANE_MODE_ATTACK_B:
                        case PLAYER_CANE_MODE_ATTACK_A_STANDING:
                        case PLAYER_CANE_MODE_ATTACK_B_STANDING:
                            if (g_gameClock.time - p->caneModeStartTime < 0.25f) {
                                goto out;
                            }
                        }
                        if (g_player->state == PLAYER_STATE_DIVE && g_gameClock.time - g_player->stateStartTime < 0.25f) {
                            goto out;
                        }
                        switch (g_player->subState) {
                        case 7:
                        case 8:
                            if (g_gameClock.time - g_player->subStateStartTime < 0.25f) {
                                goto out;
                            }
                        }
                    }
                }
            }
        }
        // The first contact made by an attached attack part: a collider is sent a hit request,
        // anything else a cane event; then the attack parts are taken out of the world again.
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
                    // A knockdown from a flying agent launches with no velocity; a knockback (or a
                    // walking agent's knockdown) launches along the part's motion, boosted, limited
                    // in speed and with a least upward speed.
                    switch (msg.kind) {
                    case HIT_KIND_KNOCKDOWN:
                        if (self->usesPitch != 0) {
                            msg.callback = (void (*)(void))LaunchObjectWithAgentVelocity;
                            self->launchVelocity = g_zeroVector;
                            break;
                        }
                    case HIT_KIND_KNOCKBACK:
                        ComputeObjectMotionInFrame(c->end[j].part, 0, &c->end[1 - j].point, &vel, 0, 0, 0);
                        Vu0::Q(vel) = Vu0::MulX(Vu0::Vec::Of(vel), Vu0::Vec::Scalar(g_agentHitVelocityBoost + 1.0f)).q;
                        ClampVectorLength(&vel, &vel, g_agentHitMaxSpeed);
                        vel.z = g_agentHitMinUpSpeed >? vel.z;
                        msg.callback = (void (*)(void))LaunchObjectWithAgentVelocity;
                        self->launchVelocity = vel;
                        break;
                    }
                    ((SwitchedCollider*)part)->desc05()->applyHit((SwitchedCollider*)part, &msg);
                } else {
                    ObjectEvent ev;
                    InitAgentContactEvent(&ev, self, part);
                    ComputeObjectMotionInFrame(c->end[j].part, 0, &other->point, &ev.velocity, 0, 0, 0);
                    ev.attackMask = ATTACK_KIND_CANE;
                    DeliverObjectEvent(&ev, 0, 0);
                }
                for (i = 0; i < self->attackPartCount; i++) {
                    ((BaseObject*)self->attackParts[i].obj)->desc->removeFromParent((BaseObject*)self->attackParts[i].obj);
                }
                break;
            }
        }
    }
out:
    FreePooledContactChain(self->world, self->attackContacts);
    self->attackContacts = 0;
}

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
    if (GetGuardSquadState(self) == AGENT_SQUAD_STATE_CALM) {
        self->requestedState = AGENT_STATE_DECIDE;
        self->requestBits = self->requestBits | 1;
    }
    p = self->mainClip;
    if (p != 0) {
        FindNearestAnimationPathTime((Animation*)p, self, 0.0f, &self->worldPos, &self->savedClipTime, 0, 0);
    }
}

// Slot 71 of the guard: a part of it that touches something deals the hit as built (1).
s32 PrepareAgentHit(Agent* self, void* source, HitRequest* offer)
{
    return 1;
}

// Slot 0x16C of the agent: always 0 (subclasses override it).
s32 CanAgentSeeTarget(void)
{
    return 0;
}

// Whether the agent should leave the player alone: only when its target is the player in state 6,
// by the player's context mode (invisible, sneaking either way, in a barrel).
s32 IsPlayerHiddenFromAgent(Agent* self)
{
    Player* t = (Player*)self->desc08()->selectTarget(self);
    if (IsObjectOfKind(t, 7) == 0) {
        return 0;
    }
    if (t->state != 6) {
        return 0;
    }
    Vec4 d;
    // The difference is kept, and a copy of it stored and used up in case 0 (vmove).
    u128 diff = Vu0::Sub(Vu0::Q(t->worldPos), Vu0::Q(self->worldPos));
    u128 dv = Vu0::Copy(diff);
    Vu0::Q(d) = dv;
    // Invisible: hidden while an invisibility vault reward is usable. Sneaking: hidden from an
    // agent on the side behind the player's x axis (in front of it when reversed), unless the curve
    // or point the player holds reveals it. In a barrel: hidden in sub-state 0x10.
    switch (t->contextMode) {
    case PLAYER_CONTEXT_MODE_INVISIBLE:
        if (GetUsableVaultRewards() & (VAULT_REWARD_INVISIBILITY | VAULT_REWARD_INVISIBLE_MOVE)) {
            return 1;
        }
        break;
    case PLAYER_CONTEXT_MODE_SNEAK:
        if (t->targetCurve != 0 && t->targetCurve->revealsPlayer != 0) {
            return 0;
        }
        if (t->targetPoint != 0 && t->targetPoint->revealsPlayer != 0) {
            return 0;
        }
        if (Vu0::ToFloat(Vu0::Dot(dv, Vu0::Q(t->worldRot.r[0]))) > 0.0f) {
            return 1;
        }
        break;
    case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
        if (t->targetCurve != 0 && t->targetCurve->revealsPlayer != 0) {
            return 0;
        }
        if (t->targetPoint != 0 && t->targetPoint->revealsPlayer != 0) {
            return 0;
        }
        if (Vu0::ToFloat(Vu0::Dot(diff, Vu0::Q(t->worldRot.r[0]))) < 0.0f) {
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

// True when facing is locked, facingHeld is set or the Stun power-up is on (Player::stunActive);
// SetAgentFacingAngles tests it.
s32 IsAgentFacingBlocked(Agent* self)
{
    s32 r = 0;
    Player* g;
    if (self->facingLocked != 0) {
        goto set;
    }
    if (self->facingHeld != 0) {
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

// Creates a keeper record (class 0x89) and queues GroupAnimationEventObjects on it; StartAgent
// calls it.
void* CreateGuardSquad(void* world)
{
    void* squad = CreateTypedRecord(0x89, world, 0, 0x436, -1);
    AppendQueuedCall(g_currentWorld, (void*)GroupAnimationEventObjects, squad, 0, 0);
    return squad;
}

// Slot 0 of the keeper: base init and the selected id set to -1.
void InitGuardSquad(GuardSquad* self)
{
    InitObject(self);
    self->selectedId = -1;
}

// Adds an agent to the keeper's list of at most 16, setting the keeper to state 0 when the list was
// empty.
void AddGuardSquadMember(GuardSquad* self, Agent* value)
{
    u32 n;

    if (self->members.count == 0) {
        SetGuardSquadState(self, AGENT_SQUAD_STATE_CALM);
    }
    n = self->members.count;
    if (n < 0x10) {
        self->members.found[n] = value;
        self->members.count = n + 1;
    }
}

// Adds a wanted id to the keeper's owned group while it has fewer than 16.
void AddGuardSquadMemberId(GuardSquad* self, s32 value) { u32 i = self->members.wantedCount; if (i < 16) { self->members.wanted[i] = value; self->members.wantedCount = i + 1; } }

// Adds a wanted id to the keeper's listed group while it has fewer than 16.
void AddGuardSquadSearchSpotId(GuardSquad* self, s32 value) { u32 i = self->searchSpots.wantedCount; if (i < 16) { self->searchSpots.wanted[i] = value; self->searchSpots.wantedCount = i + 1; } }

// Removes an agent from the keeper's member list and sets the keeper to state 3 when none are left.
void RemoveGuardSquadMember(GuardSquad* self, Agent* value)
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
                SetGuardSquadState(self, AGENT_SQUAD_STATE_EMPTY);
            }
        }
    }
}

// Resolves the squad's lists of wanted ids into agents: each found object of the owned list
// is added to its members and told its squad, and each of the listed list is added to the keeper's
// list, up to 16 of each.
void ResolveGuardSquadIds(GuardSquad* self)
{
    // The members, each told its squad, then the search spot objects.
    for (s32 i = 0; i < self->members.wantedCount; i++) {
        Agent* found = (Agent*)FindFirstObjectByIdMode4(g_currentWorld, self->members.wanted[i], self);
        if (found != 0) {
            s32 n = self->members.count;
            if ((u32)n < 16) {
                self->members.found[n] = found;
                self->members.count = n + 1;
                found->squad = self;
            }
        }
    }
    for (s32 i = 0; i < self->searchSpots.wantedCount; i++) {
        Agent* found = (Agent*)FindFirstObjectByIdMode4(g_currentWorld, self->searchSpots.wanted[i], self);
        if (found != 0) {
            s32 n = self->searchSpots.count;
            if ((u32)n < 16) {
                self->searchSpots.found[n] = found;
                self->searchSpots.count = n + 1;
                            }
        }
    }
}

// Groups the state objects that the members' main clips refer to: for each member agent it gathers
// the objects its clip triggers and gives each its own timeout group (owned by the keeper), putting
// objects with the same id (groupId) of later members into the same group.
void GroupAnimationEventObjects(GuardSquad* self)
{
    GatheredStateResetObjects* arr;
    s32 i;
    s32 j;
    s32 k;
    s32 m;

    // Each member's patrol objects, gathered for the time of the grouping.
    PushBackMemoryMark();
    arr = (GatheredStateResetObjects*)AllocateZeroedBackMemory(self->members.count * 8);
    for (i = 0; i < self->members.count; i++) {
        Agent* agent = self->members.found[i];
        if (agent->mainClip != 0) {
            GatherAnimationEventObjects((Animation*)agent->mainClip, agent, &arr[i].count, (BaseObject***)&arr[i].items);
        }
    }
    // Each ungrouped object starts a group the squad keeps; the later members' objects of the same
    // groupId join it.
    for (i = 0; i < self->members.count; i++) {
        GatheredStateResetObjects* e = &arr[i];
        for (j = 0; j < e->count; j++) {
            StateResetObject* node = e->items[j];
            if (node->group == 0) {
                node->group = CreateStateResetGroup();
                ((ItemTimeoutGroup*)node->group)->keeper = self;
                AppendToSmallList((StateResetGroup*)node->group, node);
                if (node->groupId != -1) {
                    for (k = i + 1; k < self->members.count; k++) {
                        GatheredStateResetObjects* e2 = &arr[k];
                        for (m = 0; m < e2->count; m++) {
                            StateResetObject* item = e2->items[m];
                            if (item->groupId == node->groupId) {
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

// Queues UpdateGuardSquad on the world once, unless the keeper is in state 3 or already queued;
// UpdateAgent calls it.
void QueueGuardSquadUpdate(GuardSquad* squad)
{
    GuardSquad* self = squad;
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
        AppendQueuedCall((World*)owner, (void*)(void (*)(void*))UpdateGuardSquad, self, -1, 0);
    }
}

// The target (slot 98) of the keeper's first member.
void* GetGuardSquadTarget(GuardSquad* self)
{
    Agent* item = self->members.found[0];
    return item->desc08()->selectTarget(item);
}

// The keeper's queued update: unless the squad is empty, records whether any member sees the
// target and changes state until ChooseGuardSquadState keeps the current one.
void UpdateGuardSquad(GuardSquad* self)
{
    s32 v;

    self->queued = 0;
    if (self->state != AGENT_SQUAD_STATE_EMPTY) {
        self->targetSeen = DoesAnyGuardSquadMemberSeeTarget(self);
        for (;;) {
            v = ChooseGuardSquadState(self);
            if (v == self->state) {
                break;
            }
            SetGuardSquadState(self, v);
        }
    }
}

// Chooses the squad's next state from whether any member sees the target: calm goes to alerted
// when one does (with a sound when every member is of kind 9), searching to alerted when one
// does or to calm when the members are done searching, and alerted back to searching when none
// does.
s32 ChooseGuardSquadState(GuardSquad* self)
{
    s32 state = self->state;
    s32 i;

    switch (state) {
    case AGENT_SQUAD_STATE_CALM:
        // Calm: alerted when a member sees the target, with the alarm sound when every member is
        // of kind 9.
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
        } else if (AreGuardSquadMembersDoneSearching(self) != 0) {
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

// True when some member sees the target; the keeper then also takes the target's position.
s32 DoesAnyGuardSquadMemberSeeTarget(GuardSquad* self)
{
    s32 i = 0;
    Agent** p = self->members.found;
    for (;;) {
        if (!(i < self->members.count)) {
            return 0;
        }
        Agent* it = *p;
        if (it->desc08()->canSeeTarget(it) != 0) {
            break;
        }
        p++;
        i++;
    }
    if (!(i < self->members.count)) {
        return 0;
    }
    {
        PlacedObject* r = (PlacedObject*)GetGuardSquadTarget(self);
        if (r != 0) {
            self->lastSeenTargetPos = r->worldPos;
        }
    }
    return 1;
}

// Asks every member for its search answer: any 2 gives 1 at once, any 0 makes the result 0,
// otherwise 1.
s32 AreGuardSquadMembersDoneSearching(GuardSquad* self)
{
    s32 result = 1;
    for (s32 i = 0; i < self->members.count; i++) {
        Agent* member = self->members.found[i];
        s32 answer = member->desc08()->answerSearchPoll(member);
        switch (answer) {
        case 1: break;
        case 0: result = 0; break;
        case 2: return 1;
        }
    }
    return result;
}

// Adds a trigger to the keeper's list of at most 4 unless it is already in it.
void AddGuardSquadStateTrigger(GuardSquad* self, StateTrigger* value) { for (s32 i = 0; i < self->triggerCount; i++) if (value == self->triggers[i]) return; s32 i = self->triggerCount; if ((u32)i < 4) { s32 next = i + 1; self->triggers[i] = value; self->triggerCount = next; } }

// Passes a mode to each of the keeper's state triggers; SetGuardSquadState sends 1, 0 and 2 on
// entering states 0, 2 and 3.
void SetGuardSquadTriggerStates(GuardSquad* self, s32 mode)
{
    for (s32 i = 0; i < self->triggerCount; i++) {
        SetStateTriggerStateFromMessage(self->triggers[i], mode);
    }
}

// Changes the squad's state. Leaving the alert removes its sound level and gives each member a
// random lose-target time; leaving the search gives each a random search end time. Entering the
// alert pushes the sound level 0x6B, sets the trigger states and the members' alertReactTime;
// entering the search assigns the members' search spots, and calm and empty set the triggers'
// states to 1 and 2.
void SetGuardSquadState(GuardSquad* self, s32 ns)
{
    s32 i;
    if (self->state == ns)
        return;
    // Leaving the alert ends its sound level and gives each member a random delay before it loses
    // the target; leaving the search a random time before it gives the search up.
    switch (self->state) {
    case AGENT_SQUAD_STATE_ALERTED:
        RemoveSoundLevelAndRecompute((SoundLevelEntry*)self->alertSoundLevel);
        i = 0;
        self->alertSoundLevel = 0;
        if (self->members.count > 0) {
            Agent** p = self->members.found;
            do {
                Agent* it = *p;
                f32 t = g_gameClock.time;
                i++;
                f32 r = RandomFloatInRange(g_guardLoseTargetDelayRange[0], g_guardLoseTargetDelayRange[1]);
                it->loseTargetTime = g_gameClock.time + r;
                p++;
            } while (i < self->members.count);
        }
        break;
    case AGENT_SQUAD_STATE_SEARCHING: {
        s32 j = 0;
        if (self->members.count > 0) {
            Agent** p = self->members.found;
            do {
                f32 t = g_gameClock.time;
                j++;
                f32 r = RandomFloatInRange(g_guardSearchTimeRange[0], g_guardSearchTimeRange[1]);
                (*p)->searchEndTime = g_gameClock.time + r;
                p++;
            } while (j < self->members.count);
        }
        break;
    }
    }
    // Entering the alert pushes its sound level and tells the triggers; a member that sees the
    // target reacts at once, the others after a random delay. Entering the search hands out the
    // search spots.
    switch (ns) {
    case AGENT_SQUAD_STATE_ALERTED:
        i = 0;
        self->alertSoundLevel = PushSoundLevel(0x6B);
        SetGuardSquadTriggerStates(self, 0);
        if (self->members.count > 0) {
            Agent** p = self->members.found;
            do {
                Agent* it = *p;
                if (it->desc08()->canSeeTarget(it) != 0) {
                    it->alertReactTime = g_gameClock.time;
                } else {
                    f32 r = RandomFloatInRange(g_guardAlertReactDelayRange[0], g_guardAlertReactDelayRange[1]);
                    it->alertReactTime = g_gameClock.time + r;
                }
                i++;
                p++;
            } while (i < self->members.count);
        }
        break;
    case AGENT_SQUAD_STATE_SEARCHING:
        AssignGuardSquadSearchSpots(self);
        break;
    case AGENT_SQUAD_STATE_CALM:
        SetGuardSquadTriggerStates(self, 1);
        break;
    case AGENT_SQUAD_STATE_EMPTY:
        SetGuardSquadTriggerStates(self, 2);
        break;
    }
    self->state = ns;
    self->stateSince = g_gameClock.time;
}

// The smaller of two counts.
static inline s32 MinOfCounts(s32 a, s32 b)
{
    return a < b ? a : b;
}

// Places the owned members: each of the first ones on the listed object nearest the target
// (taken once, in a zeroed back-memory array), with its heading; the rest at random around the
// target, on a ring whose radius grows with their count.
void AssignGuardSquadSearchSpots(GuardSquad* self)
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
        Agent* spotObject = self->searchSpots.found[best];
        i++;
        GetObjectWorldPosition(spotObject, &member->searchSpot);
        GetObjectWorldRotation(spotObject, &rot);
        member->searchHeading = ArctangentOfRatio(rot.r[0].y, rot.r[0].x);
    }
    PopBackMemoryMark();
    // Members left over without a spot stand on a ring around where the target was last seen,
    // spread evenly from its heading with some jitter; the ring grows with the squad.
    if (i != self->members.count) {
        f32 cnt = (f32)self->members.count;
        f32 radius = cnt * g_guardSquadSearchSpacing[0] * 0.15915494f;
        f32 step = 6.2831855f / cnt;
        PlacedObject* target = (PlacedObject*)GetGuardSquadTarget(self);
        f32 ang0;
        if (target != 0) {
            ang0 = ArctangentOfRatio(target->velocity.y, target->velocity.x);
        } else {
            ang0 = 0.0f;
        }
        for (; i < self->members.count; i++) {
            Agent* member = self->members.found[i];
            f32 jitter = RandomFloatInRange(g_guardSquadSearchAngleJitter[0], g_guardSquadSearchAngleJitter[1]);
            f32 ang = WrapAngle(ang0 + jitter * step);
            f32 radiusScale = RandomFloatInRange(g_guardSquadSearchRadiusScale.c[0], g_guardSquadSearchRadiusScale.c[1]);
            ComputePolarOffset((Vec3*)&offset, ang, radiusScale * radius, 0.0f);
            u128 spot = Vu0::Add(Vu0::Q(self->lastSeenTargetPos), Vu0::Q(offset));
            member->searchHeading = ang;
            Vu0::Q(member->searchSpot) = spot;
            ang0 = WrapAngle(ang0 + step);
        }
    }
}

LINKER_REMNANT(func_001CC3F8);
