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

// Collider::colliderFlags bits this file uses (see collider.h and collider.cpp's ColliderFlagBit).
#define AGENT_FLAG_NIBBLE36_MASK ((u64)0xF0 << 32)          // the 4-bit field at bits 36-39
#define AGENT_FLAG_NIBBLE36_TWO ((u64)1 << 37)              // that field set to 2
#define AGENT_FLAG_ATTACK_VOLUME ((u64)1 << 43)             // an attack volume, as player.cpp's COLLIDER_FLAG_ATTACK_VOLUME
#define AGENT_FLAG_TREE_FREE ((u64)1 << 55)                 // free, and so are all its children

// The class ids the agent looks for (IsObjectOfKind, FindFirstObjectByIdGathered).
#define AGENT_CLASS_SWITCHED_COLLIDER 0x05  // switched_collider.h: guards and the other classes under it
#define AGENT_CLASS_OBJECT_CYCLER 0x40      // object_cycler.h
#define AGENT_CLASS_OBJECT_GATHERER 0x41    // object_gatherer.h
#define AGENT_CLASS_OBJECT_POOL 0x8C        // object_pool.h

// BaseObjectDescriptor::flags bits (as effect.cpp names them).
#define AGENT_CLASS_FLAG_PLACED 0x01    // a placed object, with a world position [inference]
#define AGENT_CLASS_FLAG_COLLIDER 0x02  // a collider
#define AGENT_CLASS_FLAG_MOVING 0x80    // moves, so it can push

// How the agent's links are looked up: in its own group, unattached objects included.
#define AGENT_LINK_SEARCH (OBJECT_SEARCH_GROUP | OBJECT_SEARCH_UNATTACHED)

// The largest float: a deadline that never comes.
#define AGENT_TIME_NEVER 3.4028235e+38f

// PlacedObject::flags bits 30 and 31 as the patrol sees them: bit 30 alone pauses it.
#define AGENT_PATROL_PAUSE_BITS 0xC0000000
#define AGENT_PATROL_PAUSED 0x40000000

// The script event a state change raises (ChangeAgentState), with two arguments.
#define AGENT_EVENT_STATE_CHANGED 15

// The notification kinds HandleAgentNotification acts on (the kind argument of slot
// sendNotification).
enum AgentNoticeKind {
    AGENT_NOTICE_PLAYER_ENDED = 5,              // msg is the animation player that ended
    AGENT_NOTICE_CONTACT_BEGAN = 0xA,
    AGENT_NOTICE_ANIMATION_MARKER = 0x13,       // a marker of a clip's player (msg->code)
    AGENT_NOTICE_ANIMATION_OBJECT = 0x15,       // a clip reached an object (ANIM_EVENT_OBJECT_CALLBACK)
    AGENT_NOTICE_STATE_OBJECT_CHANGED = 0x16,   // a listened-to object changed state (msg->code)
    AGENT_NOTICE_HIT = 0x17,                    // something was hit (HandleAgentObjectEvent and other hit handlers)
};

// Agent::requestBits: what ApplyPendingAgentChanges does at the next update.
enum AgentRequestBit {
    AGENT_REQUEST_CHANGE_STATE = 1,     // change to requestedState
    AGENT_REQUEST_END_STATE_CLIP = 2,   // the state player ended: stop it
};

// A quadratic in t (c[0] + t * (c[1] + t * c[2])) on 16 bytes, as in hit_count_collider: the file's
// .data starts on 16 (0x274C18 to 0x274C20 is padding after the previous file's), and 0x274C54
// to 0x274C5F is the quadratic's own.
struct __attribute__((aligned(16))) PaddedQuadratic { f32 c[3]; };

// What a state change tells the script (event 15): the old state and where the new one is.
struct StateChangeArgs { s32* oldSlot; s32* stateSlot; };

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

// Slot 0 of the agent: set-up after the turning collider's. No state or path graph yet (-1), an
// attack range up to 300 with a cooldown of 0.2 to 0.5 s and an aim limit of 10 degrees, no state
// or secondary clip ids, its own flag table bit, gravity scale 1.5, and the taunt and lose-target
// deadlines never.
void InitAgent(Agent* self)
{
    // The attack range and cooldown, and no state or secondary clip yet.
    InitTurningCollider(self);
    f32 attackRange = 300.0f;
    self->state = AGENT_STATE_NONE;
    self->pathGraphId = -1;
    self->colliderFlags = (self->colliderFlags & ~AGENT_FLAG_NIBBLE36_MASK) | AGENT_FLAG_NIBBLE36_TWO;
    self->attackRangeMax = attackRange;
    self->attackCooldownMin = 0.2f;
    self->attackCooldownMax = 0.5f;
    self->attackAngleLimit = 0.17453294f;   // 10 degrees
    self->attackRangeMin = 0;
    s32 i;
    for (i = 16; i >= 0; i--) self->stateClips[i].id = -1;
    // leapFractionRange's second word is padding in the struct; the taunt delay is reached the
    // same way (a pointer taken here) because self->tauntDelayMax schedules the store differently.
    f32* leapFractions = &self->leapFractionRange;
    f32* tauntDelays = (f32*)&self->tauntDelayMin;
    s32 noId = -1;
    for (i = 16; i >= 0; i--) self->secondaryClips[i].id = noId;
    // Its own bit of the flag table, set once it is defeated, then the defaults of the leap, taunt,
    // push and fade settings. (The flag nibble is stored twice, as retail does.)
    f32 one = 1.0f;
    s32 flagIndex = TakeFlagTableIndex(&g_flagTable);
    s32 on = 1;
    s32 none = -1;
    self->defeatedFlagIndex = flagIndex;
    self->colliderFlags = (self->colliderFlags & ~AGENT_FLAG_NIBBLE36_MASK) | AGENT_FLAG_NIBBLE36_TWO;
    self->usesStartPhase = on;
    self->secondaryTargetKey = none;
    self->chaseTurnCoefficients[0] = one;
    self->coinDropCount = none;
    SetSwitchedColliderEnabled(self, 0);
    f32 never = AGENT_TIME_NEVER;
    self->gravityScale = 1.5f;
    self->startPhase = -1.0f;   // negative: a random start phase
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
    s32 ownFlagIndex = self->defeatedFlagIndex;
    void* ownSquad = self->squad;
    CopySwitchedCollider(self, (SwitchedCollider*)src);
    self->defeatedFlagIndex = ownFlagIndex;
    self->squad = ownSquad;

    self->copySource = src;
}

// Slot 15 of the agent: after loading, looks up the path graph, the secondary target and the member
// group by their ids (or builds the group when none is given).
void PostLoadAgent(Agent* self)
{
    PostLoadPlacedObject(self);
    if (self->pathGraphId != -1) {
        self->pathGraph = (PointGraphObject*)FindFirstObjectByIdMode4(self->world, self->pathGraphId, self);
    }
    if (self->secondaryTargetKey != -1) {
        PickAgentSecondaryTarget(self);
    }
    if (self->hasMemberGroupId != 0) {
        if (self->memberGroupId != -1) {
            self->memberGroup = FindFirstObjectById(self->world, AGENT_LINK_SEARCH, self->memberGroupId, self);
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

// Slot 16 of the agent: resolves its links and clips, creates a squad (adding itself) when it
// has none, takes the first secondary clip as its followed mesh, finds its attack parts and
// projectile pool, enters AGENT_STATE_DECIDE and, if it was already defeated (its flag table bit is
// set), queues its own removal from the world.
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
    // The attack parts: found by id, marked as attack volumes and taken out of the world until an
    // attack uses them.
    for (s32 j = 0; j < self->attackPartCount; j++) {
        AgentMeshKey* key = &self->attackParts[j];
        Collider* part = (Collider*)FindFirstObjectById(self->world, AGENT_LINK_SEARCH, key->key, self);
        key->obj = part;
        if (part != 0) {
            part->colliderFlags |= AGENT_FLAG_ATTACK_VOLUME;
            ((Collider*)key->obj)->desc->removeFromParent((Collider*)key->obj);
        }
    }
    // The projectile pool: by its id, or the first object pool gathered.
    if (self->hasProjectilePoolId != 0) {
        if (self->projectilePoolId != -1) {
            self->projectilePool = (ObjectPool*)FindFirstObjectById(self->world, AGENT_LINK_SEARCH, self->projectilePoolId, self);
        }
    } else {
        self->projectilePool = (ObjectPool*)FindFirstObjectByIdGathered(self->world, AGENT_LINK_SEARCH, AGENT_CLASS_OBJECT_POOL, self);
    }
    SetTurningColliderGravityScale(self, self->gravityScale);
    ChangeAgentState(self, AGENT_STATE_DECIDE, 0);
    // A guard already defeated on an earlier visit leaves the world at once.
    if (TestFlagTableBit(&g_flagTable, self->defeatedFlagIndex)) {
        AppendQueuedCall(self->world, (void*)RemoveAgentFromParent, self, 0, 0);
    }
}

// Slot 56 of the agent: whether it may touch other: when colliders may anyway, when other is one of
// its own projectiles, or, once defeated, anything not free (falling to the floor, not through it
// [inference]).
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
        if ((other->colliderFlags & AGENT_FLAG_TREE_FREE) == 0) {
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
    self->searchEndTime = AGENT_TIME_NEVER;
    self->alertReactTime = AGENT_TIME_NEVER;
    self->tauntTime = AGENT_TIME_NEVER;
    self->loseTargetTime = AGENT_TIME_NEVER;

}

// c[0] + t * (c[1] + t * c[2]): one of the file's PaddedQuadratic curves (or a field holding one).
static inline f32 EvaluateQuadratic(const f32* c, f32 t)
{
    return c[0] + t * (c[1] + t * c[2]);
}

// value clamped to g_unitRange, 0 to 1.

static inline f32 LimitToUnitRange(f32 value)
{
    f32* range = &g_unitRange.lo;
    f32 lo = range[0];
    f32 hi = range[1];
    f32 clamped;
    if (value < lo) {
        clamped = lo;
    } else if (hi < value) {
        clamped = hi;
    } else {
        clamped = value;
    }
    return clamped;
}

// scale times the vector at vector, into dst (the quadword helpers' product).
static inline void StoreScaledQuadword(Vec4* dst, f32 scale, u8* vector)
{
    s128 scaleWide;
    StoreFloatAsQuadword((u128*)&scaleWide, scale);
    s128 scaleCopy = scaleWide;
    s128 vectorWide;
    CopyQuadword((u128*)&vectorWide, vector);
    StoreQuadword((u128*)dst, ScaleQuadword(scaleCopy, vectorWide));
}

// The agent's per-step motion: while following a clip's own motion it pushes along the clip's root
// motion; with a pitch it steers by the turn blend; during a leap (until arrivalTime) it follows a
// Hermite curve; when hurt it steers by the clip's progress; otherwise it takes the plain turning
// collider step. Slot 28 of the agent.
void StepAgent(Agent* self, f32 dt)
{
    // Clip motion: push toward where the state clip's root motion puts the agent this step.
    if (self->followsClipMotion != 0) {
        Vec4 motion;
        Vec4 force;
        AnimationPlayer* player = self->statePlayer;
        PositionCurve* curve = player->anim->movedTrack->pos;
        (**(AgentMotionFn**)curve)(curve, self, 0, 0, &motion, player->time, player->speed);
        Vu0::Q(force) = Vu0::DivX(Vu0::Add(Vu0::Vec::Of(motion), Vu0::Vec::Of(self->headingVelocity)), Vu0::Vec::Scalar(dt)).q;
        Vu0::Q(force) = Vu0::RotateMembers(self->headingMatrix, Vu0::Q(force));
        AddColliderForce(self, &force);
        TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnGain);
    // A flying agent: steer the velocity toward the heading, less the more it has to turn (and,
    // while chasing, the nearer the goal).
    } else if (self->usesPitch != 0) {
        Vec4 steerVelocity;
        Mat3 scaledRotCopy;
        Mat3 scaledRot;
        // The angle between where it faces and where it should head, through the turn blend curve.
        f32 turnAngle = __builtin_fabsf(Arccosine(Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->rot.r[0]), Vu0::Q(self->headingMatrix.r[0])))));
        f32 blend = LimitToUnitRange(EvaluateQuadratic(g_agentTurnBlendCoefficients.c, turnAngle));
        if (self->state == AGENT_STATE_CHASE) {
            f32 goalDistance = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->snappedGoal), Vu0::Q(self->worldPos))));
            blend = blend * LimitToUnitRange(EvaluateQuadratic(self->chaseTurnCoefficients, goalDistance));
        }
        // The heading velocity (root motion, reversed) taken into the world frame and scaled by
        // -blend.
        // Row by row: a loop over the three rows is not unrolled the same way and grows the code.
        u128 negBlend = Vu0::Scalar(-blend);
        Vu0::Q(scaledRot.r[0])
 = Vu0::MulX(Vu0::Q(self->worldRot.r[0]), negBlend);
        Vu0::Q(scaledRot.r[1]) = Vu0::MulX(Vu0::Q(self->worldRot.r[1]), negBlend);
        Vu0::Q(scaledRot.r[2]) = Vu0::MulX(Vu0::Q(self->worldRot.r[2]), negBlend);

        CopyBytes(&scaledRotCopy, &scaledRot, 0x30);
        Vu0::Q(steerVelocity) = Vu0::Rotate(scaledRotCopy, Vu0::Q(self->headingVelocity));
        SteerColliderTowardPosition(self, 0, 0, &steerVelocity, (f32*)self->velocitySpring, dt);
        TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnGain);
    // A leap in flight: follow the Hermite curve to the landing point.
    } else if (g_gameClock.time < self->arrivalTime) {
        Vec4 hermitePos;
        Vec4 hermiteVelocity;
        Vec4 force;
        f32 timeLeft = self->arrivalTime - g_gameClock.time;
        EvaluateHermiteVectorSegment(timeLeft, timeLeft <? dt, 1.0f, &self->pos, &self->velocity, &self->hermiteEnd, &self->hermiteEndVelocity, &hermitePos, &hermiteVelocity, 0);
        Vu0::Q(force) = Vu0::DivX(Vu0::Sub(Vu0::Q(hermiteVelocity), Vu0::Q(self->velocity)), Vu0::Scalar(dt));
        ClampVectorLength(&force, &force, 20000.0f);
        AddColliderForce(self, &force);
        TurnColliderTowardRotation(self, dt, &self->headingMatrix, &self->turnGain);
    // Hurt: steer back toward the heading, harder as the hurt clip plays on, with gravity.
    } else if (self->state == AGENT_STATE_HURT && self->hurtSteers != 0) {
        Vec4 ratesB;
        Vec4 ratesA;
        f32 clipProgress;
        AnimationPlayer* player = self->statePlayer;
        if (player != 0) {
            clipProgress = player->time / player->anim->length;
        } else {
            clipProgress = 1.0f;
        }
        f32 blend = LimitToUnitRange(EvaluateQuadratic(g_agentSteerBlendCoefficients.c, clipProgress));
        StoreScaledQuadword(&ratesA, blend, (u8*)&g_agentSteerRatesA);
        StoreScaledQuadword(&ratesB, blend, (u8*)&g_agentSteerRatesB);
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
    PlacedObject* target = (PlacedObject*)self->desc08()->selectTarget(self);
    if (target == 0) {
        return 0.0f;
    }
    Vec4 offset;
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(target->worldPos), Vu0::Q(self->worldPos));
    f32 targetAngle = ArctangentOfRatio(offset.y, offset.x);
    return WrapAngle(targetAngle - ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x));
}

// Sets the agent's heading and pitch and rebuilds its heading matrix from them (yaw and pitch, or a
// turn about the up axis when it has no pitch), unless facing is blocked.
void SetAgentFacingAngles(Agent* self, f32 heading, f32 pitch)
{
    if (IsAgentFacingBlocked(self) != 0) return;
    s32 usesPitch = self->usesPitch;
    self->heading = heading;
    self->pitch = pitch;
    if (usesPitch != 0) {
        BuildYawPitchMatrix(heading, pitch, &self->headingMatrix);
    } else {
        BuildAxisAngleMatrix((const Vec4*)&g_unitZVector, heading, &self->headingMatrix);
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
        s32 chosen = self->desc08()->chooseState(self);
        if (chosen == self->state) break;
        ChangeAgentState(self, chosen, 0);
    }
}

// What ComputeObjectSteeringHeading gives back: the heading and pitch the animation's motion
// points along and the speed it moves at.
struct AnimationSteering {
    f32 heading;
    f32 pitch;
    f32 speed;
};

// Turns the agent the way its animation moves it: takes the heading (and pitch) from the clip's
// motion, and scales the clip's speed by the ratio of the agent's real speed to the clip's so the
// two agree.
void FaceAgentFromAnimationMotion(Agent* self)
{
    AnimationSteering steer;
    f32 zero = 0.0f;   // a float register: storing the constant directly becomes an integer store
    steer.pitch = zero;

    ComputeObjectSteeringHeading(g_frameDt, self->heading, self, 0, 0, &steer.heading, self->usesPitch ? &steer.pitch : 0, &steer.speed);
    f32 realSpeed = Vu0::ToFloat(Vu0::Length(Vu0::Q(self->headingVelocity)));
    if (0.0001f < steer.speed && 0.0001f < realSpeed) {
        self->mainPlayer->speed *= realSpeed / steer.speed;
    }
    f32 pitch = steer.pitch;   // read first, as retail loads it before the heading
    SetAgentFacingAngles(self, steer.heading, pitch);
}

// Sets the agent's heading matrix to a times b.

static inline void MulRotationInto(Agent* self, const Mat3& a, const Mat3& b)
{
    Mat3 product;
    Vec4 row0;
    Vec4 row1;
    Vec4 row2;
    Vu0::Q(row0) = Vu0::RotateUntied(a, Vu0::Q(b.r[0]));
    product.r[0] = row0;
    Vu0::Q(row1) = Vu0::RotateUntied(a, Vu0::Q(b.r[1]));
    product.r[1] = row1;
    Vu0::Q(row2) = Vu0::RotateUntied(a, Vu0::Q(b.r[2]));
    product.r[2] = row2;
    self->headingMatrix = product;
}

// Slot 17 of the agent, its per-frame update: the turning collider's, the secondary target and the decoy target
// (the player's contact owner while the squad is not alerted [inference: the Decoy power-up's
// decoy]). Then it applies pending changes, settles the state, takes the heading velocity from the
// state clip's root motion, runs the state methods, delivers its attack hits and, with
// alignsToFloor set, aligns to the floor.
void UpdateAgent(Agent* self, f32 dt)
{
    Vec4 push;
    Mat3 headingTurn;
    Mat3 floorTilt;
    s32 floorSide;
    UpdateTurningCollider(self, dt);
    // Pick the secondary target again, then the decoy: while the squad is not alerted a guard that
    // can see the player's attached decoy takes it as its target.
    if (self->repicksSecondaryTarget != 0) {
        PickAgentSecondaryTarget(self);
    }
    void* decoy = self->decoyTarget;
    if (decoy == 0) {
        if (((GuardSquad*)self->squad)->state != AGENT_SQUAD_STATE_ALERTED) {
            Player* target = (Player*)self->desc08()->selectTarget(self);
            if (target != 0 && target == g_player) {
                if (target->decoy != 0 && IsObjectAttached(target->decoy) != 0) {
                    SetAgentDecoyTarget(self, g_player->decoy);
                    if (self->desc08()->canSeeTarget(self) == 0) {
                        SetAgentDecoyTarget(self, 0);
                    } else {
                        for (s32 i = 0; i < ((GuardSquad*)self->squad)->members.count; i++) {
                            if (((GuardSquad*)self->squad)->members.found[i] != self) {
                                SetAgentDecoyTarget(self, g_player->decoy);
                            }
                        }
                    }
                }
            }
        }
    } else if (IsObjectAttached((Collider*)decoy) == 0 || ((GuardSquad*)self->squad)->state != AGENT_SQUAD_STATE_ALERTED) {
        SetAgentDecoyTarget(self, 0);
    }
    // On landing while the loop-back is armed, restart the clip (slot 96, RestartAgentClip).
    if (self->loopBackArmed != 0 && FindColliderFloorContact(self, 0, 0) != 0) {
        ((AgentSlotFn)self->desc08()->restartClip)(self);
    }
    ApplyPendingAgentChanges(self);
    SettleAgentState(self);
    // The heading velocity: the state clip's root motion, reversed, or none.
    AnimationPlayer* player = self->statePlayer;
    if (player != 0 && player->anim->movedTrack != 0) {
        PositionCurve* curve = player->anim->movedTrack->pos;
        if (curve != 0) {
            curve->vt->eval(curve, self, player->time, player->speed, 0, 0, &self->headingVelocity);
            u128 minusOne = Vu0::FromFloat(-1.0f);
            Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(self->headingVelocity), minusOne);
            Vu0::Q(push) = minusOne;   // a dead store retail makes too: without it the code differs
        } else {
            self->headingVelocity = g_zeroVector;
        }
    } else {
        self->headingVelocity = g_zeroVector;
    }
    // Goal and state methods, the squad's turn and the attack hits.
    self->desc08()->updateGoal(self, 0);
    ((AgentSlotFn)self->desc08()->updateState)(self);
    if (self->squad != 0) {
        QueueGuardSquadUpdate((GuardSquad*)self->squad);
    }
    DeliverAgentAttackHits(self);
    // Stand on the floor: tilt the heading's turn onto the floor normal (straight up off the
    // ground).
    if (self->alignsToFloor != 0) {
        BodyContact* floor = (BodyContact*)FindColliderFloorContact(self, 0, &floorSide);
        if (floor != 0) {
            Vec4 sideSignCopy;
            u128 sideSign = Vu0::FromFloatAt(g_contactSideSigns[floorSide]);
            Vu0::Q(push) = Vu0::MulX(Vu0::Q(floor->normal), sideSign);
            Vu0::Q(sideSignCopy) = sideSign;   // dead, as in retail: without it the code differs
        } else {
            push = g_unitZVector;
        }
        BuildAxisAngleMatrix((const Vec4*)&g_unitZVector, self->heading, &headingTurn);
        BuildShortestArcRotation(&g_unitZVector, &push, &floorTilt);
        MulRotationInto(self, floorTilt, headingTurn);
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
    s32 next = self->state;
    s32 squadState = GetGuardSquadState(self);

    // A due taunt overrides everything but defeat and hurt.
    if (self->tauntTime < g_gameClock.time && self->state != AGENT_STATE_DEFEATED && self->state != AGENT_STATE_HURT
        && self->stateClips[AGENT_STATE_TAUNT].obj != 0) {
        next = AGENT_STATE_TAUNT;
    } else {
        switch (self->state) {
        case AGENT_STATE_DECIDE:
            switch (squadState) {
            case AGENT_SQUAD_STATE_SEARCHING:
                next = AGENT_STATE_GO_TO_SEARCH;
                break;
            case AGENT_SQUAD_STATE_CALM:
                next = AGENT_STATE_RETURN;
                break;
            case AGENT_SQUAD_STATE_ALERTED:
                next = AGENT_STATE_NOTICE;
                break;
            }
            break;
        case AGENT_STATE_PATROL:
            switch (squadState) {
            case AGENT_SQUAD_STATE_SEARCHING:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_GO_TO_SEARCH;
                }
                break;
            case AGENT_SQUAD_STATE_CALM:
                // Calm: idle without a patrol clip or while the patrol is paused (flag bits 30 and 31).
                if (self->mainPlayer != 0) {
                    if ((self->flags & AGENT_PATROL_PAUSE_BITS) == AGENT_PATROL_PAUSED) {
                        next = AGENT_STATE_IDLE;
                    }
                } else {
                    next = AGENT_STATE_IDLE;
                }
                break;
            case AGENT_SQUAD_STATE_ALERTED:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_NOTICE;
                }
                break;
            }
            break;
        case AGENT_STATE_IDLE:
            switch (squadState) {
            case AGENT_SQUAD_STATE_SEARCHING:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_GO_TO_SEARCH;
                }
                break;
            case AGENT_SQUAD_STATE_CALM:
                // Calm: back to the patrol once it is no longer paused.
                if (self->mainPlayer != 0) {
                    if ((self->flags & AGENT_PATROL_PAUSE_BITS) == 0) {
                        next = AGENT_STATE_PATROL;
                    }
                }
                break;
            case AGENT_SQUAD_STATE_ALERTED:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_NOTICE;
                }
                break;
            }
            break;
        case AGENT_STATE_PATROL_ACTION:
            switch (squadState) {
            case AGENT_SQUAD_STATE_CALM:
                break;
            case AGENT_SQUAD_STATE_SEARCHING:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_GO_TO_SEARCH;
                }
                break;
            case AGENT_SQUAD_STATE_ALERTED:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_NOTICE;
                }
                break;
            }
            break;
        case AGENT_STATE_GO_TO_SEARCH:
            switch (squadState) {
            case AGENT_SQUAD_STATE_SEARCHING:
                if (HasAgentReachedPathEnd(self)) {
                    next = AGENT_STATE_SEARCH;
                }
                break;
            case AGENT_SQUAD_STATE_CALM:
                next = AGENT_STATE_GIVE_UP_SEARCH;
                break;
            case AGENT_SQUAD_STATE_ALERTED:
                next = AGENT_STATE_NOTICE;
                break;
            }
            break;
        case AGENT_STATE_SEARCH:
            switch (squadState) {
            case AGENT_SQUAD_STATE_CALM:
                if (self->searchEndTime < g_gameClock.time) {
                    next = AGENT_STATE_GIVE_UP_SEARCH;
                }
                break;
            case AGENT_SQUAD_STATE_SEARCHING:
                if (self->pathValid == 0) {
                    next = AGENT_STATE_GO_TO_SEARCH;
                }
                break;
            case AGENT_SQUAD_STATE_ALERTED:
                next = AGENT_STATE_NOTICE;
                break;
            }
            break;
        case AGENT_STATE_RETURN:
            switch (squadState) {
            case AGENT_SQUAD_STATE_CALM:
                if (HasAgentReachedPathEnd(self)) {
                    next = AGENT_STATE_PATROL;
                }
                break;
            case AGENT_SQUAD_STATE_SEARCHING:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_GO_TO_SEARCH;
                }
                break;
            case AGENT_SQUAD_STATE_ALERTED:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_NOTICE;
                }
                break;
            }
            break;
        case AGENT_STATE_GIVE_UP_SEARCH:
            switch (squadState) {
            case AGENT_SQUAD_STATE_SEARCHING:
                next = AGENT_STATE_GO_TO_SEARCH;
                break;
            case AGENT_SQUAD_STATE_CALM:
                if (self->statePlayer == 0) {
                    next = AGENT_STATE_RETURN;
                }
                break;
            case AGENT_SQUAD_STATE_ALERTED:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_NOTICE;
                }
                break;
            }
            break;
        case AGENT_STATE_LOSE_TARGET:
        case AGENT_STATE_TAUNT:
        case AGENT_STATE_HURT:
            if (self->statePlayer == 0) {
                next = AGENT_STATE_DECIDE;
            }
            break;
        case AGENT_STATE_CHASE:
            // Chase: face the target at the path's end or when the clip ends, attack when in reach.
            switch (squadState) {
            case AGENT_SQUAD_STATE_CALM:
            case AGENT_SQUAD_STATE_SEARCHING:
                if (self->loseTargetTime < g_gameClock.time) {
                    next = AGENT_STATE_LOSE_TARGET;
                }
                break;
            case AGENT_SQUAD_STATE_ALERTED:
                if (self->statePlayer == 0) {
                    next = AGENT_STATE_FACE_TARGET;
                } else if (self->stateClips[AGENT_STATE_ATTACK].obj != 0 && self->desc08()->canAttackTarget(self) != 0) {
                    next = AGENT_STATE_ATTACK;
                } else if (HasAgentReachedPathEnd(self) != 0 && self->stateClips[AGENT_STATE_FACE_TARGET].obj != 0) {
                    next = AGENT_STATE_FACE_TARGET;
                }
                break;
            }
            break;
        case AGENT_STATE_FACE_TARGET:
            // Face the target: attack when in reach, chase again once the path is gone.
            switch (squadState) {
            case AGENT_SQUAD_STATE_CALM:
            case AGENT_SQUAD_STATE_SEARCHING:
                if (self->loseTargetTime < g_gameClock.time) {
                    next = AGENT_STATE_LOSE_TARGET;
                }
                break;
            case AGENT_SQUAD_STATE_ALERTED:
                if (self->stateClips[AGENT_STATE_ATTACK].obj != 0 && self->desc08()->canAttackTarget(self) != 0) {
                    next = AGENT_STATE_ATTACK;
                } else if (self->pathValid == 0 && self->stateClips[AGENT_STATE_CHASE].obj != 0) {
                    next = AGENT_STATE_CHASE;
                }
                break;
            }
            break;
        case AGENT_STATE_ATTACK:
            // Attack: chase again when the clip ends.
            switch (squadState) {
            case AGENT_SQUAD_STATE_CALM:
            case AGENT_SQUAD_STATE_SEARCHING:
                if (self->loseTargetTime < g_gameClock.time) {
                    next = AGENT_STATE_LOSE_TARGET;
                }
                break;
            case AGENT_SQUAD_STATE_ALERTED:
                if (self->statePlayer == 0) {
                    next = AGENT_STATE_CHASE;
                }
                break;
            }
            break;
        case AGENT_STATE_NOTICE:
            if (self->statePlayer == 0) {
                next = AGENT_STATE_CHASE;
            }
            break;
        }
    }
    return next;
}

// Sets the point the agent heads for: snaps a copy to its path graph and takes it as the working
// goal unless a valid path exists and the new point is still near the old one.
void SetAgentGoalPoint(Agent* self, Vec4* point)
{
    Vec4 snapped;
    self->goalPoint = *point;
    snapped = self->goalPoint;
    if (self->pathGraph != 0) {
        SnapPointToOwnerGraph(self->pathGraph, &snapped, &snapped);
    }
    if (self->pathValid != 0) {
        u128 offset = Vu0::Sub(Vu0::Q(self->snappedGoal), Vu0::Q(snapped));
        s32 movedAway = g_agentGoalFarDistance < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(offset, offset)));
        if (movedAway) {
            self->pathValid = 0;
        }
    }
    if (self->pathValid == 0) {
        self->snappedGoal = snapped;
    }
}

// True when the path is valid and the agent has passed its last point; ChooseAgentState tests it to
// end return, go-to-search and chase.
s32 HasAgentReachedPathEnd(Agent* self)
{
    s32 result = 0;
    if (self->pathValid != 0) {
        result = self->pathIndex == self->pathCount;
    }
    return result;
}

// Filter of BuildAgentPath's floor search (GatherCollidersInBox): refuses an attack volume that
// cannot be pushed and any switched collider (the guards among them), object cycler or object
// gatherer, and accepts the rest as floor to land on.
s32 IsAgentPathBlocker(void* context, Collider* candidate)
{
    // An attack volume counts only when it can be pushed.
    if ((candidate->colliderFlags & AGENT_FLAG_ATTACK_VOLUME) != 0) {
        if ((candidate->desc->flags & AGENT_CLASS_FLAG_MOVING) == 0)
            return 0;
        if (candidate->pushFactor == 0.0f)
            return 0;
    }
    // Guards and the other switched colliders, object cyclers and gatherers are not ground.
    if (IsObjectOfKind(candidate->root, AGENT_CLASS_SWITCHED_COLLIDER) != 0 || IsObjectOfKind(candidate->root, AGENT_CLASS_OBJECT_CYCLER) != 0
        || IsObjectOfKind(candidate->root, AGENT_CLASS_OBJECT_GATHERER) != 0)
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
        u128 start = Vu0::Q(self->worldPos);
        Vu0::Q(self->pathPoints[0]) = start;
        f32 leapLength = __builtin_fabsf(self->leapSpan);
        u128 goal = Vu0::Q(self->snappedGoal);
        f32 goalDistance = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(goal, start), Vu0::Sub(goal, start))));
        Vec4 leapEnd;
        if (leapLength < goalDistance) {
            f32 fraction = leapLength / goalDistance;
            Vu0::Q(leapEnd) = Vu0::MulXSum(goal, Vu0::Scalar(fraction), start, Vu0::Scalar(1.0f - fraction));
        } else {
            Vu0::Q(leapEnd) = goal;
        }
        Vec4 snappedEnd;
        if (self->pathGraph != 0) {
            SnapPointToOwnerGraph(self->pathGraph, &leapEnd, &snappedEnd);
        } else {
            snappedEnd = leapEnd;
        }
        f32 reach = (leapLength <? goalDistance) * 0.5f;
        Vec4 landing = snappedEnd;
        while (IsNearPoint(Vu0::Vec::Of(landing), Vu0::Vec::Of(self->worldPos), reach)) {
            f32 longer = leapLength + 100.0f;
            leapLength = longer <? goalDistance;
            f32 fraction = leapLength / goalDistance;
            Vu0::Q(landing) = Vu0::MulXSum(Vu0::Q(self->snappedGoal), Vu0::Scalar(fraction), Vu0::Q(self->worldPos), Vu0::Scalar(1.0f - fraction));
            SnapPointToOwnerGraph(self->pathGraph, &landing, &landing);
        }
        // Drop the landing point onto the floor below it (within 500 up or down), at the agent's
        // foot height.
        PushBackMemoryMark();
        Vec4 probeBelow;
        Vec4 probeAbove;
        ColliderSpan span;
        s32 foundCount;
        Collider** found;
        Vu0::Set(probeBelow, Vu0::MulAddX(Vu0::Q(landing), Vu0::Q(g_unitZVector), Vu0::Scalar(-500.0f)));
        Vu0::Set(probeAbove, Vu0::MulAddX(Vu0::Q(landing), Vu0::Q(g_unitZVector), Vu0::Scalar(500.0f)));
        GatherCollidersInBox(self->world, self, &probeBelow, &probeAbove, IsAgentPathBlocker, self, &foundCount, &found);
        if (FindNearestSpanObject(1, &probeAbove, &probeBelow, foundCount, found, &span) != 0) {
            f32 footHeight = -((f32*)self->mesh.verts)[(self->probeIndex << 2) + 2] - 1.0f;
            if (self->contactsDisabled != 0) footHeight += self->probeDepth;
            Vu0::Q(landing) = Vu0::MulAddX(Vu0::Q(span.q[0]), Vu0::Q(g_unitZVector), Vu0::Scalar(footHeight));
        }
        PopBackMemoryMark();
        self->pathPoints[1] = landing;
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

// value clamped to the range range[0] to range[1].
static inline f32 ClampTo(f32 value, const f32* range)
{
    f32 lo = range[0];
    f32 hi = range[1];
    f32 clamped;
    if (value < lo)
        clamped = lo;
    else if (hi < value)
        clamped = hi;
    else
        clamped = value;
    return clamped;
}

// Turns the agent along its path: skips the points it is already near, takes the direction to the
// next one (or the last segment's) as the yaw, and when it faces with a pitch (usesPitch) works the
// pitch out from the horizontal and vertical distance to the goal through two clamped curves.
void FaceAgentAlongPath(Agent* self)
{
    ((AgentSlotFn)self->desc08()->buildPath)(self);

    // Skip the path points already within reach.
    for (;;) {
        if (!(self->pathIndex < self->pathCount)) break;
        s32 i = self->pathIndex;
        u128 offset = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->pathPoints[i]));
        s32 outOfReach = g_agentFacingFarDistance < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(offset, offset)));
        if (outOfReach) break;
        self->pathIndex = i + 1;
    }
    Vec4 dir;
    if (self->pathIndex < self->pathCount) {
        Vu0::Set(dir, Vu0::Sub(Vu0::Q(self->pathPoints[self->pathIndex]), Vu0::Q(self->worldPos)));
    } else {
        s32 count = self->pathCount;
        Vu0::Set(dir, Vu0::Sub(Vu0::Q(self->pathPoints[count - 1]), Vu0::Q(self->pathPoints[count - 2])));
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
        u128 toGoal = Vu0::Sub(Vu0::Q(self->snappedGoal), Vu0::Q(self->worldPos));
        f32 goalDistance = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(toGoal, toGoal)));
        f32 height = self->snappedGoal.z - self->worldPos.z;
        switch (self->state) {
        case AGENT_STATE_GO_TO_SEARCH: case AGENT_STATE_SEARCH: case AGENT_STATE_NOTICE: case AGENT_STATE_TAUNT:
        case AGENT_STATE_CHASE: case AGENT_STATE_FACE_TARGET: case AGENT_STATE_ATTACK: case 15:   // 15: the unnamed state
            height += self->pitchAimLift;
            break;
        }
        f32 distanceFactor = EvaluateQuadratic(g_agentPitchDistanceCoefficients.c, goalDistance);
        distanceFactor = ClampTo(distanceFactor, g_agentPitchDistanceLimits.c);
        f32 heightAbs = __builtin_fabsf(height);
        f32 heightFactor = EvaluateQuadratic(g_agentPitchHeightCoefficients.c, heightAbs);
        heightFactor = ClampTo(heightFactor, g_agentPitchHeightLimits);
        pitch = distanceFactor * heightFactor * g_agentPitchScale[0];
        if (height < 0.0f) pitch = -pitch;
    }
    SetAgentFacingAngles(self, yaw, pitch);
}

// Turns the agent toward its goal point: heading and pitch from the direction to it.
void FaceAgentTowardGoalPoint(Agent* self)
{
    f32 heading;
    f32 pitch;
    ConvertOffsetToSpherical(&self->goalPoint, &self->worldPos, &heading, &pitch, 0);
    SetAgentFacingAngles(self, heading, pitch);
}

// Slot 94 of the agent: keeps its goal point for its state. Notice, taunt, chase, face-target and
// attack aim at its target (slot 98, selectTarget); on entering a state (onEntry, from
// EnterAgentState) return aims at the patrol path (or its starting point without a patrol) and
// go-to-search at the squad's search spot.
void UpdateAgentGoal(Agent* self, s32 onEntry)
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
        if (onEntry != 0) {
            // Return to the patrol clip's path, at its nearest point or where the patrol was left;
            // without a patrol, to the starting point.
            if (self->mainClip != 0) {
                switch (self->resumeKind) {
                case 0:
                    FindNearestAnimationPathTime((Animation*)self->mainClip, self, self->savedClipTime, &self->worldPos, &self->resumeTime, &goal, 0);
                    break;
                case 1: {
                    self->resumeTime = self->savedClipTime;
                    PoseSource* mover = FindEntryByObjectId((Animation*)self->mainClip, self)->mover;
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
        if (onEntry != 0) SetAgentGoalPoint(self, &self->searchSpot);
        break;
    }
}

// Writes 1 to *out when the path is valid and the agent is within the last two points, else 0.
void IsAgentNearPathEnd(Agent* self, s32* out) { if (self->pathValid && self->pathIndex >= self->pathCount - 2) { *out = 1; return; } *out = 0; }

// Creates the agent's main animation player from its state object's clip, binds it to the object
// and puts the agent's own position and orientation attachments, when it has them, into mode 5.
void CreateAgentAnimationPlayer(Agent* self)
{
    StateResetObject* stateObject = ((StateResetObject*)self->stateObject);
    if (stateObject->id2DC != 0) {
        s32 binding[2];
        binding[0] = stateObject->id;
        binding[1] = (s32)self;
        CreateAnimationPlayer((Animation*)stateObject->id2DC, self, 1, (TargetBinding*)binding, 1, &self->mainPlayer, 0.0f, 1.0f);
        AddAnimationPlayerRecordCallback(self->mainPlayer, (PlacedObject**)((self->stateObject)));
        Attachment* attachment = FindPlayerAttachmentByOwner(self->mainPlayer, GetEffectiveObjectId(self));
        if ((void*)attachment == self->positionAttachment) {
            attachment->positionMode = 5;
        }
        if ((void*)attachment == self->orientationAttachment) {
            attachment->rotationMode = 5;
        }
    }
}

// Slot 90 of the agent, its per-frame state work (from UpdateAgent): patrol and idle face the way
// the animation moves them when an attachment drives it, a patrol action steers by its animation and
// runs the object's timeouts, return, go-to-search and chase face along the path, and notice,
// taunt, face-target and attack face the goal point.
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
            AnimationSteering steer;
            f32 zero = 0.0f;   // a float register, as in FaceAgentFromAnimationMotion
            steer.pitch = zero;
            ComputeObjectSteeringHeading(g_frameDt, self->heading, self, 0, 0, &steer.heading, self->usesPitch ? &steer.pitch : 0, &steer.speed);
            f32 pitch = steer.pitch;
            SetAgentFacingAngles(self, steer.heading, pitch);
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

// Moves the agent to a new state: drops a pending change request, calls the leave and enter slots
// (91 and 92) around storing the state and the time it began, and tells the script
// (AGENT_EVENT_STATE_CHANGED) the old and new state. context goes to both slots (a clip to play).
void ChangeAgentState(Agent* self, s32 state, void* context)
{
    self->requestBits &= ~AGENT_REQUEST_CHANGE_STATE;
    if (self->state == state) return;
    s32 oldState = self->state;
    self->desc08()->leaveState(self, state, context);
    self->state = state;
    self->stateTime = g_gameClock.time;
    self->desc08()->enterState(self, oldState, context);
    StateChangeArgs args;
    args.oldSlot = &oldState;
    args.stateSlot = &self->state;
    TriggerScriptEvent(self, AGENT_EVENT_STATE_CHANGED, 2, &args);
}

// Forces a state (from the script): -1 releases the forced state, any other state holds it (no
// ChooseAgentState changes) and changes to it.
void ForceAgentState(Agent* self, s32 state, void* context)
{
    if (state == -1) {
        self->stateForced = 0;
    } else {
        self->stateForced = 1;
        ChangeAgentState(self, state, context);
    }
}

// Slot 91 of the agent, run as it leaves its state for nextState: remembers the clip's phase,
// clears the clip-motion, facing, state-lock and loop-back flags and takes the attack parts out of
// the world. Per state it then saves and stops the patrol, hands a patrol action's object back,
// starts the attack cooldown, turns contacts back on after hurt (or a revival from defeat) or
// clears the lose-target deadline. The state player is stopped last.
void LeaveAgentState(Agent* self, s32 nextState)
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
        if (self->mainPlayer != 0 && nextState != AGENT_STATE_IDLE) {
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
        if (nextState == AGENT_STATE_PATROL) {
            self->resumeTime = self->savedClipTime;
        }
        break;
    case AGENT_STATE_ATTACK:
        self->nextAttackTime = g_gameClock.time + RandomFloatInRange(self->attackCooldownMin, self->attackCooldownMax);
        break;
    case AGENT_STATE_DEFEATED:
        // Defeated, then revived: contacts on again, as after a hurt.
        self->state = nextState;
        InitContactPairFlags(g_currentWorld, self);
    case AGENT_STATE_HURT:
        self->contactsDisabled = 0;
        break;
    case AGENT_STATE_LOSE_TARGET:
        self->loseTargetTime = AGENT_TIME_NEVER;
        break;
    }
    if (self->statePlayer != 0) {
        StopAnimationPlayer(self->statePlayer);
        self->statePlayer = 0;
        self->requestBits &= ~AGENT_REQUEST_END_STATE_CLIP;
    }
}

// Slot 92 of the agent, run as it enters its new state from previousState: follows the state's
// secondary clip as the mesh, does the per-state work (the patrol clip resumed, the coin drop,
// defeated flag and fade-out on defeat, one hit used up when hurt, the search, notice and taunt
// deadlines cleared), then plays the state's clip (or clipOverride) on the state player at the
// remembered phase and faces along the path or at the goal.
void EnterAgentState(Agent* self, s32 previousState, Animation* clipOverride)
{
    Animation* clip;
    Animation* secondaryClip;

    // The state's clip (or the one given) and its secondary clip, which the agent's mesh follows.
    if (clipOverride != 0) {
        clip = clipOverride;
    } else {
        clip = (Animation*)self->stateClips[self->state].obj;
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
        if (((Animation*)self->mainClip) != 0 && previousState != AGENT_STATE_IDLE) {
            Attachment* attachment;
            CreateAnimationPlayerWithoutPresetTargets(((Animation*)self->mainClip), self, self->resumeTime, self->savedClipSpeed, 1, &self->mainPlayer);
            attachment = FindPlayerAttachmentByOwner(self->mainPlayer, GetEffectiveObjectId(self));
            if ((void*)attachment == self->positionAttachment) {
                attachment->positionMode = 5;
            }
            if ((void*)attachment == self->orientationAttachment) {
                attachment->rotationMode = 5;
            }
        }
        break;
    case AGENT_STATE_DEFEATED: {
        Quad4 dropPoint;
        s32 count;
        BaseObject** list;
        // Drop the coins, take the patrol's objects out of their groups, set the defeated flag, let
        // go of the target and fade out after the clip.
        TransformPointBetweenFrames(self, 0, (Vec4*)self->coinDropOffset, (Vec4*)&dropPoint);
        DropRewardPickups(&g_assistController, &dropPoint, self->coinDropCount, self->coinDropKeepsCountdowns);
        InitContactPairFlags(g_currentWorld, self);
        if (((Animation*)self->mainClip) != 0) {
            s32 i;
            PushBackMemoryMark();
            i = 0;
            GatherAnimationEventObjects(((Animation*)self->mainClip), self, &count, &list);
            while (i < count) {
                BaseObject* object = list[i++];
                RemoveFromSmallList((StateResetGroup*)((StateResetObject*)object)->group, (StateResetObject*)object);
            }
            PopBackMemoryMark();
        }
        SetFlagTableBit(&g_flagTable, self->defeatedFlagIndex);
        if (((BaseObject*)self->target) != 0) {
            ((BaseObject*)self->target)->desc->removeListener(((BaseObject*)self->target), self);
            self->target = 0;
        }
        if (self->fadesOut != 0) {
            f32 fadeDelay = self->fadeDelay;
            if (clip != 0) {
                fadeDelay += clip->length;
            }
            FadeOutPlacedObject(self, fadeDelay);
        }
        self->contactsDisabled = 1;
        break;
    }
    case AGENT_STATE_HURT:
        self->contactsDisabled = 1;
        self->hitsLeft--;
        break;
    case AGENT_STATE_SEARCH:
        self->searchEndTime = AGENT_TIME_NEVER;
        SetAgentFacingAngles(self, self->searchHeading, 0.0f);
        break;
    case AGENT_STATE_NOTICE:
        self->alertReactTime = AGENT_TIME_NEVER;
        break;
    case AGENT_STATE_TAUNT:
        self->tauntTime = AGENT_TIME_NEVER;
        break;
    }

    if (clip != 0) {
        f32 phase;
        s32 playMode;
        // The phase to start the clip at: idle's start phase (random when negative) on the first
        // state, else the last clip's phase when the new clip is the same or in the same clip
        // group, else 0.
        if (self->state == AGENT_STATE_IDLE && self->usesStartPhase != 0) {
            f32 fixedPhase = self->startPhase;
            phase = (0.0f <= fixedPhase) ? fixedPhase : RandomFloatInRange(0.0f, 1.0f);
        } else {
            Animation* lastClip = ((Animation*)self->lastClip);
            if (lastClip == 0) {
                phase = 0.0f;
            } else if (clip == lastClip) {
                phase = self->lastClipPhase;
            } else {
                s32 i;
                phase = 0.0f;
                for (i = 0; i < self->clipGroupCount; i++) {
                    AgentClipGroup* group = &self->clipGroups[i];
                    u32 j;
                    for (j = 0; j < 4; j++) {
                        if (((BaseObject*)self->lastClip)->id == group->ids[j]) {
                            break;
                        }
                    }
                    if (j < 4) {
                        for (j = 0; j < 4; j++) {
                            if (((BaseObject*)clip)->id == group->ids[j]) {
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
        playMode = (phase != 0.0f) ? 3 : 1;
        if (previousState == AGENT_STATE_DEFEATED) {
            playMode |= 4;
        }
        if (self->bindingKey == -1 || self->bindingObject == 0) {
            CreateAnimationPlayerWithoutPresetTargets(clip, self, phase * clip->length, 1.0f, playMode, &self->statePlayer);
        } else {
            CreateAnimationPlayer(clip, self, 1, (TargetBinding*)&self->bindingKey, playMode, &self->statePlayer, phase * clip->length, 1.0f);
        }
        self->lastClip = clip;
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

// The state of the agent's squad (AGENT_SQUAD_STATE_EMPTY when it has none).
s32 GetGuardSquadState(Agent* self) { if (!self->squad) return AGENT_SQUAD_STATE_EMPTY; return ((GuardSquad*)self->squad)->state; }

// Slot 45 of the agent, an object event on it: ignored while requests are blocked or when it comes
// from its own projectile; otherwise the generic handler runs. When a damaging hit lands, the agent
// turns with the push, is hurt (hits left) or defeated, tells its member group where it was hit and
// which way it is pushed and sends itself AGENT_NOTICE_HIT.
s32 HandleAgentObjectEvent(Agent* self, ObjectEvent* ev)
{
    SlotMessage msg;
    if (self->requestsBlocked != 0) {
        return 1;
    }
    if (self->projectilePool != 0 && (ev->source->desc->flags & AGENT_CLASS_FLAG_COLLIDER) != 0 && IsObjectInPool(self->projectilePool, (Collider*)ev->source) != 0) {
        return 1;
    }
    s32 handled = HandleObjectEvent(self, ev);
    if (handled == 0 || (ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) == 0) {
        return handled;
    }
    // The hit counts: the extra clip that answers to the attack, if any, plays as the hurt or
    // defeat clip.
    void* hitClip = 0;
    s32 i = self->extraClipCount;
    while (--i >= 0) {
        PendingAgentEntry* entry = &self->extraClips[i];
        if (entry->mask & ev->attackMask) {
            hitClip = entry->obj;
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
    ChangeAgentState(self, self->hitsLeft > 0 ? AGENT_STATE_HURT : AGENT_STATE_DEFEATED, hitClip);
    // Tell the member group where the agent was hit and in which direction it is pushed.
    if (self->memberGroup != 0) {
        msg.kind = 6;   // the hit message [inference]
        Vu0::Q(msg.vb) = Vu0::Q(self->worldPos);
        msg.vb.z = ev->pos.z;
        if (ev->source != 0 && (ev->source->desc->flags & AGENT_CLASS_FLAG_PLACED) != 0) {
            Vu0::Q(msg.va) = Vu0::DivX(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(ev->source->worldPos)), Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(ev->source->worldPos))));
        } else {
            Vu0::Set(msg.va, Vu0::NormalizeOrMoved(Vu0::Q(ev->velocity), Vu0::Q(g_unitXVector)));
        }
        self->memberGroup->desc->receiveMessage(self->memberGroup, &msg);
    }
    ((HitNotice*)&msg)->receiver = self;
    ((HitNotice*)&msg)->source = ev->source;
    self->desc->sendNotification(self, AGENT_NOTICE_HIT, &msg);
    return handled;
}

// BaseObjectDescriptor::flags bits this part of the file tests: each marks a class and all its
// subclasses (config/us/classes.tsv's flags column).
enum AgentClassFlag {
    CLASS_FLAG_COLLIDER = 0x2,              // class 0x03 (g_colliderClass) and below
    CLASS_FLAG_SWITCHED_COLLIDER = 0x8,     // class 0x05 (g_switchedColliderClass) and below
    CLASS_FLAG_CHILD_GROUP_OBJECT = 0x20,   // class 0x3B (g_childGroupObjectClass) and 0x3C to 0x3F
};

// A guard's answer to its squad's search poll (slot answerSearchPoll, AreGuardSquadMembersDoneSearching).
enum AgentSearchAnswer {
    AGENT_SEARCH_GOING_ON = 0,  // still searching: the squad keeps searching
    AGENT_SEARCH_DONE = 1,      // done, if every other member is too
    AGENT_SEARCH_OVER_NOW = 2,  // ends the squad's search at once
};

// The animation markers (ANIM_EVENT_MARKER keys) the guards' clips carry; HandleAgentNotification
// acts on them.
enum AgentClipMarker {
    AGENT_MARKER_ROOT_MOTION = 0x138,       // take the clip's root motion as velocity now
    AGENT_MARKER_FIRE_PROJECTILE = 0x1A5,   // launch the next object of the projectile pool
    AGENT_MARKER_FOLLOW_MOTION_ON = 0x1A6,  // follow the clip's motion until ..._OFF
    AGENT_MARKER_FOLLOW_MOTION_OFF = 0x1A7,
    AGENT_MARKER_FACING_LOCK_ON = 0x1A8,
    AGENT_MARKER_FACING_LOCK_OFF = 0x1A9,
    AGENT_MARKER_STATE_LOCK_ON = 0x1AA,
    AGENT_MARKER_STATE_LOCK_OFF = 0x1AB,
    AGENT_MARKER_LEAP_BEGIN = 0x1AC,        // measure the leap from the next three markers
    AGENT_MARKER_LEAP_END = 0x1AD,
    AGENT_MARKER_TAKE_OFF = 0x1AE,          // launch toward the next path point
    AGENT_MARKER_ARM_LOOP_BACK = 0x1AF,     // loop the airborne part until landing
    AGENT_MARKER_AIRBORNE_LOOP = 0x1B0,     // where the airborne loop starts again
    AGENT_MARKER_LANDING = 0x1B1,           // the end of the airborne part; landing restarts here
    AGENT_MARKER_HIT_IMMUNE_ON = 0x1B2,
    AGENT_MARKER_HIT_IMMUNE_OFF = 0x1B3,
};

// Slot 76 of the agent: refuses (0) when slot 75 refuses the kind; otherwise builds an event from
// the request (its source, an attack kind from the request's kind, the agent as target at its
// position) and returns whether an object takes it.
s32 ApplyHitToAgent(Agent* self, HitRequest* req)
{
    ObjectEvent event;

    if (self->desc05()->isImmuneToHit(self, req->kind) != 0) return 0;
    FillMemory(&event, 0, sizeof(event));
    event.source = (PlacedObject*)req->source;
    event.target = self;
    // A sink passes through; otherwise a child group object (class 0x3B and its subclasses)
    // hits as a projectile, anything else as a cane.
    if (req->kind == HIT_KIND_SINK) {
        event.attackMask = req->kind;
    } else if (event.source == 0) {
        event.attackMask = ATTACK_KIND_CANE;
    } else if (event.source->desc->flags & CLASS_FLAG_CHILD_GROUP_OBJECT) {
        event.attackMask = ATTACK_KIND_PROJECTILE;
    } else {
        event.attackMask = ATTACK_KIND_CANE;
    }
    event.pos = self->worldPos;
    return DeliverObjectEvent(&event, 0, 0) != 0;
}

// Slot 75 of the agent: true while the agent's requests are blocked.
s32 IsAgentImmuneToHit(Agent* self, s32 kind) { return self->requestsBlocked != 0; }

// Acts on the agent's request bits once per update: ending the state clip stops its player (a
// defeated guard's is instead parked at its last frame for good), then a requested state change
// is made.
void ApplyPendingAgentChanges(Agent* self)
{
    if (self->requestBits == 0) {
        return;
    }
    if (self->requestBits & AGENT_REQUEST_END_STATE_CLIP) {
        if (self->statePlayer != 0) {
            if (self->state != AGENT_STATE_DEFEATED) {
                StopAnimationPlayer(self->statePlayer);
                self->statePlayer = 0;
            } else {
                self->statePlayer->time = self->statePlayer->anim->length;
                self->statePlayer->delay = 3.4028235e+38f;  // never resumes
            }
        }
        self->requestBits &= ~AGENT_REQUEST_END_STATE_CLIP;
    }
    if (self->requestBits & AGENT_REQUEST_CHANGE_STATE) {
        ChangeAgentState(self, self->requestedState, 0);
    }
}

// Slot of the agent called at the take-off marker: starts a leap to the next path point (or the
// last). The flight time is the horizontal distance over leapSpan, clamped to leapFractionRange,
// times leapDuration; the launch velocity lands there under gravity. Sets the arrival time,
// faces the direction of travel (reversed when leapSpan is negative) and keeps the end point and
// end velocity as the Hermite curve StepAgent follows.
void SteerAgentAlongPath(Agent* self)
{
    s32 last = self->pathCount - 1;
    s32 index = self->pathIndex;
    index = (index < last) ? index : last;
    Vec4 target;
    Vu0::Q(target) = Vu0::Q(self->pathPoints[index]);
    Vec4 toTarget;
    Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(target), Vu0::Q(self->worldPos));
    f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(toTarget), Vu0::Q(toTarget))));
    f32 fraction = ClampToRange((ValueRange*)&self->leapFractionRange, dist / __builtin_fabsf(self->leapSpan));
    f32 time = fraction * self->leapDuration;
    // Ballistic launch: v = d / time - gravity * time / 2.
    Vec4 vel;
    Vu0::Q(vel) = Vu0::MulXSum(Vu0::Q(toTarget), Vu0::Scalar(1.0f / time), Vu0::Q(self->gravity), Vu0::Scalar(time * -0.5f));
    self->desc02()->setVelocity(self, &vel);
    self->arrivalTime = g_gameClock.time + time;
    f32 speed = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(toTarget), Vu0::Q(toTarget))));
    // The landing point and the velocity there (v + gravity * time) end the Hermite curve.
    self->hermiteEnd = target;
    u128 endVelocity = Vu0::MulAddX(Vu0::Q(vel), Vu0::Q(self->gravity), Vu0::Scalar(time));
    Vu0::Q(self->hermiteEndVelocity) = endVelocity;
    // Face the direction of travel and take the heading velocity from the launch.
    if (1.0f < speed) {
        f32 heading = ArctangentOfRatio(toTarget.y, toTarget.x);
        if (self->leapSpan < 0.0f) heading += 3.14159265f;
        SetAgentFacingAngles(self, heading, 0.0f);
        // The -1 splat is also stored to a stack slot, dead in the C but needed for the match:
        // without it the function differs.
        Vec4 negativeOne;
        u128 minusOne = Vu0::FromFloat(-1.0f);
        u128 localVel = Vu0::RotateTransposed(self->headingMatrix, Vu0::MulX(Vu0::Q(vel), minusOne));
        Vu0::Q(negativeOne) = minusOne;
        Vu0::Q(self->headingVelocity) = localVel;
    } else {
        self->headingVelocity = g_zeroVector;
    }
}

// Slot 96 of the agent, run when a leap lands while the loop back is armed: disarms it, drops
// the path and the arrival time, and seeks the state clip to its landing marker.
void RestartAgentClip(Agent* self)
{
    self->loopBackArmed = 0;
    self->pathValid = 0;
    f32 landingTime = GetAnimationMarkerTime(self->statePlayer->anim, AGENT_MARKER_LANDING);
    SeekAnimationPlayer(self->statePlayer, 0, landingTime, 1.0f);
    self->arrivalTime = 0;
}

// True when a contact with other counts against the agent's target (key is the target side's
// collider): only for the current target; never while taunting, defeated or hurt; always while
// chasing, facing or attacking it; otherwise only for a part of the agent itself or an object of
// its projectile pool.
s32 TestAgentTargetContact(Agent* self, s32 key, Collider* other)
{
    if (key != (s32)self->target)
        return 0;
    switch (self->state) {
    case AGENT_STATE_TAUNT:
    case AGENT_STATE_DEFEATED:
    case AGENT_STATE_HURT:
        return 0;
    case AGENT_STATE_CHASE:
    case AGENT_STATE_FACE_TARGET:
    case AGENT_STATE_ATTACK:
        return 1;
    }
    // The shared yes and no exits are labels: early returns (plain, nested, || and &&
    // forms tried) lay the yes block out after the no tests and change the branches.
    if (!other)
        goto no;
    if (other->root == self->root)
        goto yes;
    if (!self->projectilePool)
        goto no;
    if (!IsObjectInPool(self->projectilePool, other))
        goto no;
yes:
    return 1;
no:
    return 0;
}

// The agent's notification handler, after the switched collider's: an ended player ends the
// state clip or clears the main clip; an object its patrol clip reaches starts the patrol action
// and that object's state changes start or end it; markers of the state clip drive root motion,
// leaps, locks, hit immunity and projectiles; a contact while a leap's loop back is armed lands
// it; and a hit on the target sets the taunt time by how many guards are nearer.
void HandleAgentNotification(Agent* self, s32 kind, AgentNotification* msg)
{
    HandleSwitchedColliderNotification(self, kind, msg);
    switch (kind) {
    // An animation player ended: the state clip's end is acted on at the next update.
    case AGENT_NOTICE_PLAYER_ENDED:
        if ((void*)msg == self->statePlayer) {
            self->requestBits |= AGENT_REQUEST_END_STATE_CLIP;
        } else if ((void*)msg == self->mainPlayer) {
            SetAgentMainClip(self, 0);
        }
        break;
    // The patrol reached an object with an action: take it and switch to the patrol action. The
    // squad's first such group gets state 1, the others 2 [inference: one group acts at a time].
    case AGENT_NOTICE_ANIMATION_OBJECT: {
        if (msg->source != self->mainPlayer) {
            break;
        }
        StateResetObject* resetObject = (StateResetObject*)msg->obj;
        self->stateObject = resetObject;
        resetObject->desc->addListener(resetObject, self);
        self->requestBits |= AGENT_REQUEST_CHANGE_STATE;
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
    case AGENT_NOTICE_STATE_OBJECT_CHANGED:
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
            self->requestBits |= AGENT_REQUEST_CHANGE_STATE;
            break;
        }
        break;
    // A marker of the state clip.
    case AGENT_NOTICE_ANIMATION_MARKER: {
        AnimationPlayer* player = (AnimationPlayer*)msg->source;
        Animation* anim = player->anim;
        if (player != self->statePlayer) {
            break;
        }
        switch (msg->code) {
        // Take the clip's root motion here as the agent's velocity.
        case AGENT_MARKER_ROOT_MOTION:
            if (anim->movedTrack == 0) {
                break;
            }
        rootMotion: {
            // The track's velocity at this time is the agent's (in the world frame), and its
            // reverse in the heading frame is the heading velocity. The -1 splat is also stored
            // to negativeOne: dead in the C but needed for the match (without it the code differs).
            Vec4 trackVel;
            Vec4 negativeOne;
            PositionCurve* curve = anim->movedTrack->pos;
            curve->vt->eval(curve, self, msg->time, player->speed, 0, 0, &trackVel);
            u128 minusOne = Vu0::FromFloat(-1.0f);
            Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(trackVel), minusOne);
            Vu0::Q(trackVel) = Vu0::Rotate(self->headingMatrix, Vu0::Q(trackVel));
            Vu0::Q(negativeOne) = minusOne;
            self->desc02()->setVelocity(self, &trackVel);
            break;
        }
        // Follow the clip's own motion until its FOLLOW_MOTION_OFF marker (the jump into the
        // root-motion case shares its tail, as retail's code does).
        case AGENT_MARKER_FOLLOW_MOTION_ON:
            if (FindAnimationMarkerEvent(anim, AGENT_MARKER_FOLLOW_MOTION_OFF) == 0) {
                break;
            }
            if (anim->movedTrack == 0 || anim->movedTrack->pos == 0) {
                break;
            }
            self->followsClipMotion = 1;
            goto rootMotion;
        case AGENT_MARKER_FOLLOW_MOTION_OFF:
            self->followsClipMotion = 0;
            break;
        // A leap begins: its span and duration come from the clip's take-off and landing
        // (the airborne loop's start, else the landing marker) markers.
        case AGENT_MARKER_LEAP_BEGIN: {
            self->leapActive = 1;
            self->pathValid = 0;
            AnimEvent* from = FindAnimationMarkerEvent(anim, AGENT_MARKER_TAKE_OFF);
            AnimEvent* mid = FindAnimationMarkerEvent(anim, AGENT_MARKER_ARM_LOOP_BACK);
            AnimEvent* to = FindAnimationMarkerEvent(anim, AGENT_MARKER_LANDING);
            AnimEvent* alt = FindAnimationMarkerEvent(anim, AGENT_MARKER_AIRBORNE_LOOP);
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
        case AGENT_MARKER_LEAP_END:
            self->leapActive = 0;
            break;
        // Take-off: launch toward the next path point.
        case AGENT_MARKER_TAKE_OFF:
            ((AgentSlotFn)self->desc08()->steerAlongPath)(self);
            break;
        // Arm the loop back: the clip loops (landing back to the airborne loop) until the agent
        // lands.
        case AGENT_MARKER_ARM_LOOP_BACK:
            self->loopBackArmed = 1;
            break;
        case AGENT_MARKER_LANDING:
            if (self->loopBackArmed != 0) {
                AnimEvent* loopStart = FindAnimationMarkerEvent(anim, AGENT_MARKER_AIRBORNE_LOOP);
                f32 seekTime = loopStart != 0 ? loopStart->time.f : msg->time;
                SeekAnimationPlayer(self->statePlayer, 0, seekTime, loopStart != 0 ? 1.0f : 0.0f);
            }
            break;
        // The state lock, the facing lock and the hit immunity, each on and off.
        case AGENT_MARKER_STATE_LOCK_ON:
            self->stateLocked = 1;
            break;
        case AGENT_MARKER_STATE_LOCK_OFF:
            self->stateLocked = 0;
            break;
        case AGENT_MARKER_FACING_LOCK_ON:
            self->facingLocked = 1;
            break;
        case AGENT_MARKER_FACING_LOCK_OFF:
            self->facingLocked = 0;
            break;
        case AGENT_MARKER_HIT_IMMUNE_ON:
            self->requestsBlocked = 1;
            break;
        case AGENT_MARKER_HIT_IMMUNE_OFF:
            self->requestsBlocked = 0;
            break;
        // Fire the next object of the projectile pool at the target.
        case AGENT_MARKER_FIRE_PROJECTILE: {
            ObjectPool* pool = self->projectilePool;
            if (pool != 0) {
                if (pool->targetId == -1) {
                    pool->target.frameObject = (PlacedObject*)self->desc08()->selectTarget(self);
                }
                LaunchChosenPoolObject(self->projectilePool, 1);
            }
            break;
        }
        }
        break;
    }
    // A contact began while the loop back is armed: the leap has landed, restart the clip.
    case AGENT_NOTICE_CONTACT_BEGAN:
        if (msg->obj == self && self->loopBackArmed != 0) {
            ((AgentSlotFn)self->desc08()->restartClip)(self);
        }
        break;
    // The target was hit on the guards' side: the guards nearer to it taunt sooner, the nearest
    // after tauntDelayMin, the others spread up to tauntDelayMax. Only colliders count as either
    // side.
    case AGENT_NOTICE_HIT: {
        Collider* mine = (((Collider*)msg->source)->desc->flags & CLASS_FLAG_COLLIDER) ? (Collider*)msg->source : 0;
        Collider* other = (((Collider*)msg->obj)->desc->flags & CLASS_FLAG_COLLIDER) ? (Collider*)msg->obj : 0;
        if (TestAgentTargetContact(self, (s32)mine, other) == 0) {
            break;
        }
        Collider* found[32];
        // Count the other guards (class 8) this hit also counts for, and those of them nearer.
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
            // The n-th nearest takes a random share between (n-1)/count and n/count of the way
            // from tauntDelayMin to tauntDelayMax.
            f32 share = RandomFloatInRange((f32)(nearer - 1) / (f32)count, (f32)nearer / (f32)count);
            self->tauntTime = g_gameClock.time + (1.0f - share) * *(f32*)&self->tauntDelayMin + share * self->tauntDelayMax;
        }
        break;
    }
    }
}

// Slot 0x170 of the agent: always AGENT_SEARCH_OVER_NOW, so a squad of plain agents ends its
// search at once (subclasses override it).
s32 AnswerAgentSearchPoll(void)
{
    return AGENT_SEARCH_OVER_NOW;
}

// value clamped to lo to hi.
static inline f32 Limit(f32 value, f32 lo, f32 hi)
{
    if (value < lo) return lo;
    if (hi < value) return hi;
    return value;
}

// Slot of the agent: whether it may attack its target now. It needs a target that is not in a hit
// phase (only switched colliders have one), at a distance inside the attack range, with its
// bearing (scaled by 0.005 per unit of distance, at most 1, so a close target may be further
// off-axis) within attackAngleLimit, the cooldown over and, with a projectile pool, a projectile
// to fire.
s32 CanAgentAttackTarget(Agent* self)
{
    SwitchedCollider* target = (SwitchedCollider*)self->desc08()->selectTarget(self);
    if (target == 0) {
        return 0;
    }
    if ((target->desc->flags & CLASS_FLAG_SWITCHED_COLLIDER) != 0) {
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
    f32 bearingScale = g_agentTargetRangeCoefficients.c[0] + dist * (g_agentTargetRangeCoefficients.c[1] + dist * g_agentTargetRangeCoefficients.c[2]);
    bearingScale = Limit(bearingScale, g_unitRange.lo, g_unitRange.hi);
    if (self->attackAngleLimit < bearingScale * bearing) {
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

// The agent's clip tables: one state clip and one secondary clip slot per state (17), and short
// lists of at most 4 extra clips and attack parts.
enum {
    AGENT_CLIP_SLOT_COUNT = 17,
    AGENT_SHORT_LIST_CAPACITY = 4,
};

// True for a valid clip slot index (0 to 16).
s32 IsAgentSlotIndex(s32 index)
{
    return (u32)index < AGENT_CLIP_SLOT_COUNT;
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
        IdObjectSlot* slot = &self->stateClips[index];
        slot->id = value;
        if (value == -1) {
            slot->obj = 0;
        } else {
            slot->obj = ResolveAgentClip(self, value);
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

// Script built-in: adds an extra clip (a hit mask and a clip id) to the agent's list of at most
// 4; ResolveAgentClips resolves the ids.
void AddAgentExtraClip(Agent* self, s32 mask, s32 id)
{
    s32 n = self->extraClipCount;
    if ((u32)n < AGENT_SHORT_LIST_CAPACITY) {
        self->extraClipCount = n + 1;
        PendingAgentEntry* entry = &self->extraClips[n];
        entry->mask = mask;
        entry->id = id;
    }
}

// Finds the animation object with the id in the world (looked up from the agent's copy source)
// and prepares it for this agent (disabled, tracks moved to the end, started); returns it or 0.
void* ResolveAgentClip(Agent* self, s32 id)
{
    Animation* clip = (Animation*)FindFirstObjectById(self->world, 0x101, id, self->copySource);
    if (clip != 0) {
        clip->enabled = 0;
        MoveObjectAnimationTrackToEnd(clip, self);
        ResolveAndStartObject(clip);
    }
    return clip;
}

// Looks up the animation objects of the 17 state clips and of the extra clip list by their ids and
// marks each id used (-1).
void ResolveAgentClips(Agent* self)
{
    IdObjectSlot* slot = self->stateClips;
    for (s32 left = AGENT_CLIP_SLOT_COUNT - 1; left >= 0; left--, slot++) {
        if (slot->id != -1) {
            slot->obj = ResolveAgentClip(self, slot->id);
            slot->id = -1;
        }
    }

    for (s32 i = 0; i < self->extraClipCount; i++) {
        PendingAgentEntry* extra = &self->extraClips[i];
        if (extra->id != -1) {
            extra->obj = ResolveAgentClip(self, extra->id);
            extra->id = -1;
        }
    }
}

// Script built-in: stores the member group id; PostLoadAgent looks it up.
void SetAgentMemberGroupId(Agent* self, s32 id)
{
    self->memberGroupId = id;
    self->hasMemberGroupId = 1;
}

// Script built-in: stores the projectile pool id that StartAgent looks up.
void SetAgentProjectilePoolId(Agent* self, s32 id)
{
    self->projectilePoolId = id;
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
    for (s32 i = 0; i < AGENT_CLIP_SLOT_COUNT; i++) {
        IdObjectSlot* slot = &self->secondaryClips[i];
        if (slot->id != -1) {
            void* clip = FindFirstObjectById(self->world, 0x101, slot->id, self);
            slot->obj = clip;
            if (clip != 0) ResolveAndStartObject((BaseObject*)clip);
        }
    }
}

// Script built-in: adds an attack part (a part object's key and the hit request kind its contact
// sends) to the agent's list of at most 4; CollideAgentWithObject tests each entry.
void AddAgentAttackPart(Agent* self, s32 key, s32 hitKind)
{
    u32 n = self->attackPartCount;
    if (n < AGENT_SHORT_LIST_CAPACITY) {
        self->attackPartCount = n + 1;
        AgentMeshKey* part = &self->attackParts[n];
        part->key = key;
        part->messageKind = hitKind;
    }
}

// Script built-in: sets the path graph object by id (-1 for none); a different object invalidates
// the current path. Does nothing when the id finds no object.
void SetAgentPathObjectId(Agent* self, s32 id)
{
    PointGraphObject* graph;
    if (id == -1) {
        graph = 0;
    } else {
        graph = (PointGraphObject*)FindFirstObjectByIdMode4(self->world, id, self);
        if (graph == 0)
            return;
    }
    if (graph != self->pathGraph)
        self->pathValid = 0;
    self->pathGraphId = id;
    self->pathGraph = graph;
}

// Slot 98 of the agent: picks the target (the decoy, else the secondary target, else the active
// switched collider, the player, dropped while it is in hit phase 2), stops listening to the old
// target and listens to the new one when it changes, and returns it.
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

// Script built-in: sets the secondary target, which SelectAgentTarget uses when there is no decoy.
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
    Vec4 leadSplat;
    // Lead each position by its horizontal velocity over g_agentLeadTime. The lead time's splat
    // is stored to leadSplat again in the loop: dead in the C but needed for the match (without
    // it the code differs).
    s32 n = GatherObjectsByMode(self->world, 5, self->secondaryTargetKey, 0, 0x20, found);
    PlacedObject* pick = 0;
    f32 bestDistSq = 3.40282347e+38f;
    vel = self->velocity;
    vel.z = 0.0f;
    Vu0::Vec leadTime;
    leadTime.q = Vu0::FromFloatAt(g_agentLeadTime);
    *(Vu0::Vec*)&leadSplat = leadTime;  // a whole-Vec copy: Vu0::Q(leadSplat) = leadTime.q differs
    Vu0::Q(here) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(vel), Vu0::Q(leadSplat));
    for (s32 i = 0; i < n; i++) {
        PlacedObject* candidate = found[i];
        vel = candidate->velocity;
        vel.z = 0.0f;
        Vu0::Q(there) = Vu0::MulAddX(Vu0::Q(candidate->pos), Vu0::Q(vel), leadTime.q);
        *(Vu0::Vec*)&leadSplat = leadTime;
        u128 delta = Vu0::Sub(Vu0::Q(here), Vu0::Q(there));
        f32 distSq = Vu0::ToFloat(Vu0::Dot(delta, delta));
        if (candidate == self->secondaryTarget) {
            distSq *= 0.5f;
        }
        if (distSq < bestDistSq) {
            bestDistSq = distSq;
            pick = candidate;
        }
    }
    self->secondaryTarget = pick;
    self->hasSecondaryTarget = 1;
}

// Script built-in: sets the decoy target, the first choice of SelectAgentTarget.
void SetAgentDecoyTarget(Agent* self, void* value)
{
    self->decoyTarget = value;
}

// Slot 0x100 of the agent: the friction and bounce of a contact: fixed constants while contacts are
// disabled, else its contact value as friction when slot 86 says it is a ground contact, else
// zeros.
void ComputeAgentContactValue(Agent* self, BodyContact* out, s32 end)
{
    if (self->contactsDisabled != 0) {
        f32 friction = g_agentDisabledContactFriction;
        f32 bounce = g_agentDisabledContactBounce[0];
        out->friction = friction;
        out->bounce = bounce;
    } else {
        if (((s32 (*)(Agent*, void*, s32))self->desc06()->isGroundContact)(self, out, end) != 0) {
            f32 friction = self->contactValue;
            out->bounce = 0.0f;
            out->friction = friction;
        } else {
            out->friction = 0.0f;
            out->bounce = 0.0f;
        }
    }
}

// Slot 62 of the agent: the turning collider's limit, and with contacts disabled a contact with
// both flag bits 0x02 and 0x10 whose surface normal points up (z above 0.7, under about 45
// degrees from vertical) gets no limit.
void ClampAgentContactLimit(Agent* self, s32 flags, ContactLimit* out)
{
    ClampTurningColliderContactLimit(self, flags, out);
    if (self->contactsDisabled != 0) {
        if ((flags & 0x12) == 0x12) {
            if (0.7f < out->contact->normal.z) {
                out->limit = 0;
            }
        }
    }
}

// Script built-in: sets the attack angle limit from degrees (stored in radians, times pi/180).
void SetAgentAttackAngleDegrees(Agent* self, f32 degrees) { self->attackAngleLimit = degrees * 0.017453294f; }

// Script built-in: hands a state trigger to the agent's squad.
void AddAgentStateTrigger(Agent* self, StateTrigger* trigger)
{
    AddGuardSquadStateTrigger((GuardSquad*)self->squad, trigger);
}

// Script built-in: adds a group of four clip ids (at most 8 groups); EnterAgentState looks for
// the old and new clip in one group to carry a blend over.
void AddAgentClipGroup(Agent* self, s32 id0, s32 id1, s32 id2, s32 id3)
{
    if ((u32)self->clipGroupCount < 8) {
        AgentClipGroup* group = &self->clipGroups[self->clipGroupCount];
        self->clipGroupCount++;
        group->ids[0] = id0;
        group->ids[1] = id1;
        group->ids[2] = id2;
        group->ids[3] = id3;
    }
}

// The agent's collision callback: adds a probe contact unless contacts are disabled and, for its
// own target (or a parentless object of class 0x4C), adds the mesh contacts between each attached
// attack part and the other collider into attackContacts, which DeliverAgentAttackHits reads.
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
        AgentMeshKey* attackPart = &self->attackParts[i];
        if (IsObjectAttached((Collider*)attackPart->obj) != 0) {
            // A sphere collider (flag bit 40) against the part's whole face tree, else the
            // faces the broad phase found. (The part is re-read from attackPart at each use: a
            // Collider* local of it changes the code.)
            if (other->colliderFlags & 0x10000000000ULL) {
                Collider* part = (Collider*)attackPart->obj;
                AddMeshContacts(other, other->sphereRadius, &other->worldPos, part, part->tree.count,
                              (FaceRef*)part->tree.nodes, 0, (PooledContact**)&self->attackContacts);
            } else if (faces != 0) {
                CreateMeshPairContacts((Collider*)attackPart->obj, other, faceCount, faces, contactContext, (PooledContact**)&self->attackContacts);
            }
        }
    }
}

// The callback of a guard's launching hit request: gives the object hit the agent's
// launchVelocity and, for the player (class 7), knocks it back.
void LaunchObjectWithAgentVelocity(Agent* self, PlacedObject* other)
{
    other->desc02()->setVelocity(other, &self->launchVelocity);
    if (IsObjectOfKind(other, 7) != 0) {
        SetPlayerState((Player*)other, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
    }
}

// The event an agent's contact sends: the agent, the part it touched as target and where the
// agent is.
inline void InitAgentContactEvent(ObjectEvent* ev, Agent* self, Collider* part)
{
    FillMemory(ev, 0, sizeof(*ev));
    ev->pos = self->worldPos;
    ev->target = part;
    ev->source = self;
}

// How long (s) a guard's attack parts spare the player after the player starts an attack on it.
#define AGENT_PLAYER_ATTACK_GRACE 0.25f

// Run each update with a target: acts on the contacts CollideAgentWithObject gathered. For the
// first contact one of its attached attack parts makes, it sends the object touched a hit request
// (for a launch it sets launchVelocity, boosted and clamped from the part's motion) or else a cane
// event, and detaches the attack parts; then it frees the contacts. Skipped while contacts are
// disabled or the guard spares the player.
void DeliverAgentAttackHits(Agent* self)
{
    void* target = self->desc08()->selectTarget(self);
    if (target == 0) {
        return;
    }
    // The skips jump to freeContacts: a helper returning whether the player is spared, or one
    // condition of && tests, keeps the answer in a register and changes the branches.
    if (self->contactsDisabled == 0) {
        BodyContact* head = self->attackContacts;
        if (head == 0) {
            goto freeContacts;
        }
        // Spare the player (or the decoy) for AGENT_PLAYER_ATTACK_GRACE after it starts a cane
        // attack, a dive, a jump attack or a Dive Collection aimed at a part of this guard,
        // unless the guard sets sparePlayerContacts, so a trade of blows goes to the player.
        Player* player = g_player;
        if (target == player || target == self->decoyTarget) {
            if (self->sparePlayerContacts == 0) {
                void* aimed = player->aimTarget;
                if (aimed != 0) {
                    aimed = ((BaseObject*)aimed)->parent;
                    if (aimed != 0 && ((PlacedObject*)aimed)->root == self) {
                        switch (player->caneMode) {
                        case PLAYER_CANE_MODE_ATTACK_A:
                        case PLAYER_CANE_MODE_ATTACK_B:
                        case PLAYER_CANE_MODE_ATTACK_A_STANDING:
                        case PLAYER_CANE_MODE_ATTACK_B_STANDING:
                            if (g_gameClock.time - player->caneModeStartTime < AGENT_PLAYER_ATTACK_GRACE) {
                                goto freeContacts;
                            }
                        }
                        if (g_player->state == PLAYER_STATE_DIVE && g_gameClock.time - g_player->stateStartTime < AGENT_PLAYER_ATTACK_GRACE) {
                            goto freeContacts;
                        }
                        switch (g_player->subState) {
                        case PLAYER_SUBSTATE_JUMP_ATTACK:
                        case PLAYER_SUBSTATE_DIVE_COLLECTION:
                            if (g_gameClock.time - g_player->subStateStartTime < AGENT_PLAYER_ATTACK_GRACE) {
                                goto freeContacts;
                            }
                        }
                    }
                }
            }
        }
        // The first contact made by an attached attack part: a collider is sent a hit request,
        // anything else a cane event; then the attack parts are taken out of the world again.
        for (BodyContact* contact = head; contact != 0; contact = contact->next) {
            s32 mySide = (contact->end[0].body != (Collider*)self);
            s32 i;
            AgentMeshKey* attackPart;
            for (i = 0; i < self->attackPartCount; i++) {
                attackPart = &self->attackParts[i];
                if (attackPart->obj == contact->end[mySide].part && IsObjectAttached((Collider*)attackPart->obj) != 0) {
                    break;
                }
            }
            if (i < self->attackPartCount) {
                ContactEnd* other = &contact->end[1 - mySide];
                Collider* part = other->part;
                HitRequest request;
                Vec4 vel;
                if (IsObjectOfKind(part, 5) != 0) {
                    InitHitRequest(&request, attackPart->messageKind, self);
                    // A knockdown from a flying agent launches with no velocity; a knockback (or a
                    // walking agent's knockdown) launches along the part's motion, boosted, limited
                    // in speed and with a least upward speed.
                    switch (request.kind) {
                    case HIT_KIND_KNOCKDOWN:
                        if (self->usesPitch != 0) {
                            request.callback = (void (*)(void))LaunchObjectWithAgentVelocity;
                            self->launchVelocity = g_zeroVector;
                            break;
                        }
                    case HIT_KIND_KNOCKBACK:
                        ComputeObjectMotionInFrame(contact->end[mySide].part, 0, &contact->end[1 - mySide].point, &vel, 0, 0, 0);
                        Vu0::Q(vel) = Vu0::MulX(Vu0::Vec::Of(vel), Vu0::Vec::Scalar(g_agentHitVelocityBoost + 1.0f)).q;
                        ClampVectorLength(&vel, &vel, g_agentHitMaxSpeed);
                        vel.z = g_agentHitMinUpSpeed >? vel.z;
                        request.callback = (void (*)(void))LaunchObjectWithAgentVelocity;
                        self->launchVelocity = vel;
                        break;
                    }
                    ((SwitchedCollider*)part)->desc05()->applyHit((SwitchedCollider*)part, &request);
                } else {
                    ObjectEvent ev;
                    InitAgentContactEvent(&ev, self, part);
                    ComputeObjectMotionInFrame(contact->end[mySide].part, 0, &other->point, &ev.velocity, 0, 0, 0);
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
freeContacts:
    FreePooledContactChain(self->world, self->attackContacts);
    self->attackContacts = 0;
}

void FindNearestAnimationPathTime(Animation* self, PlacedObject* owner, f32 start, Vec4* point, f32* outT, Vec4* outPos,
                   Vec4* outDir);

// Replaces the agent's patrol (main) clip: stops the running player, has a calm guard decide its
// state again, and finds the time on the new clip's path nearest the agent.
void SetAgentMainClip(Agent* self, void* clip)
{
    if (clip == self->mainClip) {
        return;
    }
    AnimationPlayer* player = (AnimationPlayer*)self->mainPlayer;
    if (player != 0) {
        StopAnimationPlayer(player);
        self->mainPlayer = 0;
    }
    self->mainClip = clip;
    if (GetGuardSquadState(self) == AGENT_SQUAD_STATE_CALM) {
        self->requestedState = AGENT_STATE_DECIDE;
        self->requestBits = self->requestBits | AGENT_REQUEST_CHANGE_STATE;
    }
    Animation* newClip = (Animation*)self->mainClip;
    if (newClip != 0) {
        FindNearestAnimationPathTime(newClip, self, 0.0f, &self->worldPos, &self->savedClipTime, 0, 0);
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

// Whether the agent should leave the player alone: only when its target is the player (class 7)
// in a context move, by the player's context mode (invisible, sneaking either way, in a barrel).
s32 IsPlayerHiddenFromAgent(Agent* self)
{
    Player* player = (Player*)self->desc08()->selectTarget(self);
    if (IsObjectOfKind(player, 7) == 0) {
        return 0;
    }
    if (player->state != PLAYER_STATE_CONTEXT) {
        return 0;
    }
    // The guard-to-player vector is kept, and a copy of it (retail's vmove) is used by the sneak
    // case and stored to toPlayerStored: the store is dead in the C but needed for the match
    // (without it the code differs).
    Vec4 toPlayerStored;
    u128 toPlayer = Vu0::Sub(Vu0::Q(player->worldPos), Vu0::Q(self->worldPos));
    u128 toPlayerCopy = Vu0::Copy(toPlayer);
    Vu0::Q(toPlayerStored) = toPlayerCopy;
    // Invisible: hidden while an invisibility vault reward is usable. Sneaking: hidden from an
    // agent on the side behind the player's x axis (in front of it when reversed), unless the curve
    // or point the player holds reveals it. In a barrel: hidden while settled in it.
    switch (player->contextMode) {
    case PLAYER_CONTEXT_MODE_INVISIBLE:
        if (GetUsableVaultRewards() & (VAULT_REWARD_INVISIBILITY | VAULT_REWARD_INVISIBLE_MOVE)) {
            return 1;
        }
        break;
    case PLAYER_CONTEXT_MODE_SNEAK:
        if (player->targetCurve != 0 && player->targetCurve->revealsPlayer != 0) {
            return 0;
        }
        if (player->targetPoint != 0 && player->targetPoint->revealsPlayer != 0) {
            return 0;
        }
        if (Vu0::ToFloat(Vu0::Dot(toPlayerCopy, Vu0::Q(player->worldRot.r[0]))) > 0.0f) {
            return 1;
        }
        break;
    case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
        if (player->targetCurve != 0 && player->targetCurve->revealsPlayer != 0) {
            return 0;
        }
        if (player->targetPoint != 0 && player->targetPoint->revealsPlayer != 0) {
            return 0;
        }
        if (Vu0::ToFloat(Vu0::Dot(toPlayer, Vu0::Q(player->worldRot.r[0]))) < 0.0f) {
            return 1;
        }
        break;
    case PLAYER_CONTEXT_MODE_BARREL:
        if (player->subState == PLAYER_SUBSTATE_CONTEXT_IDLE) {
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
    return self->facingLocked != 0 || self->facingHeld != 0 || (g_player != 0 && g_player->stunActive != 0);
}

// The most members, member ids, search spots and search spot ids a squad lists.
enum { GUARD_SQUAD_LIST_CAPACITY = 16 };

// Creates a guard squad record (class 0x89) and queues GroupAnimationEventObjects on it;
// StartAgent calls it.
void* CreateGuardSquad(void* world)
{
    void* squad = CreateTypedRecord(0x89, world, 0, 0x436, -1);
    AppendQueuedCall(g_currentWorld, (void*)GroupAnimationEventObjects, squad, 0, 0);
    return squad;
}

// Slot 0 of the squad: base init and no patrol action group selected (-1).
void InitGuardSquad(GuardSquad* self)
{
    InitObject(self);
    self->selectedId = -1;
}

// Adds a guard to the squad's list of at most 16; the first one makes the squad calm.
void AddGuardSquadMember(GuardSquad* self, Agent* member)
{
    u32 n;

    if (self->members.count == 0) {
        SetGuardSquadState(self, AGENT_SQUAD_STATE_CALM);
    }
    n = self->members.count;
    if (n < GUARD_SQUAD_LIST_CAPACITY) {
        self->members.found[n] = member;
        self->members.count = n + 1;
    }
}

// Script built-in: adds a member's id for ResolveGuardSquadIds, while there are fewer than 16.
void AddGuardSquadMemberId(GuardSquad* self, s32 id)
{
    u32 n = self->members.wantedCount;
    if (n < GUARD_SQUAD_LIST_CAPACITY) {
        self->members.wanted[n] = id;
        self->members.wantedCount = n + 1;
    }
}

// Script built-in: adds a search spot object's id for ResolveGuardSquadIds, while there are fewer
// than 16.
void AddGuardSquadSearchSpotId(GuardSquad* self, s32 id)
{
    u32 n = self->searchSpots.wantedCount;
    if (n < GUARD_SQUAD_LIST_CAPACITY) {
        self->searchSpots.wanted[n] = id;
        self->searchSpots.wantedCount = n + 1;
    }
}

// Removes a guard from the squad's member list, closing the gap; the squad is empty when none
// are left.
void RemoveGuardSquadMember(GuardSquad* self, Agent* member)
{
    s32 i;
    for (i = 0; i < self->members.count; i++) {
        if (self->members.found[i] == member) break;
    }
    if (i >= self->members.count) return;
    s32 left = self->members.count - 1;
    self->members.count = left;
    Agent** slot = &self->members.found[i];
    CopyMemory(slot, slot + 1, (left - i) * sizeof(*slot));
    if (self->members.count <= 0) {
        SetGuardSquadState(self, AGENT_SQUAD_STATE_EMPTY);
    }
}

// Resolves the squad's lists of wanted ids: each member found is added (up to 16) and told its
// squad, then each search spot object found is added (up to 16).
void ResolveGuardSquadIds(GuardSquad* self)
{
    for (s32 i = 0; i < self->members.wantedCount; i++) {
        Agent* member = (Agent*)FindFirstObjectByIdMode4(g_currentWorld, self->members.wanted[i], self);
        if (member != 0) {
            s32 n = self->members.count;
            if ((u32)n < GUARD_SQUAD_LIST_CAPACITY) {
                self->members.found[n] = member;
                self->members.count = n + 1;
                member->squad = self;
            }
        }
    }
    for (s32 i = 0; i < self->searchSpots.wantedCount; i++) {
        Agent* spot = (Agent*)FindFirstObjectByIdMode4(g_currentWorld, self->searchSpots.wanted[i], self);
        if (spot != 0) {
            s32 n = self->searchSpots.count;
            if ((u32)n < GUARD_SQUAD_LIST_CAPACITY) {
                self->searchSpots.found[n] = spot;
                self->searchSpots.count = n + 1;
            }
        }
    }
}

// Queued by CreateGuardSquad: groups the patrol action objects the members' main clips reach.
// Each such object not yet grouped gets a new group the squad keeps, and the later members'
// objects with the same groupId join it.
void GroupAnimationEventObjects(GuardSquad* self)
{
    GatheredStateResetObjects* gathered;
    s32 i;
    s32 j;
    s32 k;
    s32 m;

    // Each member's patrol objects, gathered for the time of the grouping.
    PushBackMemoryMark();
    gathered = (GatheredStateResetObjects*)AllocateZeroedBackMemory(self->members.count * sizeof(*gathered));
    for (i = 0; i < self->members.count; i++) {
        Agent* agent = self->members.found[i];
        if (agent->mainClip != 0) {
            GatherAnimationEventObjects((Animation*)agent->mainClip, agent, &gathered[i].count, (BaseObject***)&gathered[i].items);
        }
    }
    for (i = 0; i < self->members.count; i++) {
        GatheredStateResetObjects* own = &gathered[i];
        for (j = 0; j < own->count; j++) {
            StateResetObject* node = own->items[j];
            if (node->group == 0) {
                node->group = CreateStateResetGroup();
                ((ItemTimeoutGroup*)node->group)->keeper = self;
                AppendToSmallList((StateResetGroup*)node->group, node);
                if (node->groupId != -1) {
                    for (k = i + 1; k < self->members.count; k++) {
                        GatheredStateResetObjects* later = &gathered[k];
                        for (m = 0; m < later->count; m++) {
                            StateResetObject* item = later->items[m];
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

// Queues UpdateGuardSquad on the world, unless the squad is empty or already queued (until the
// update runs); UpdateAgent calls it.
void QueueGuardSquadUpdate(GuardSquad* self)
{
    if (self->state == AGENT_SQUAD_STATE_EMPTY) {
        return;
    }
    if (self->queued != 0) {
        return;
    }
    self->queued = 1;
    AppendQueuedCall(g_currentWorld, (void*)UpdateGuardSquad, self, -1, 0);
}

// The target (slot 98) of the squad's first member.
void* GetGuardSquadTarget(GuardSquad* self)
{
    Agent* first = self->members.found[0];
    return first->desc08()->selectTarget(first);
}

// The squad's queued update: unless the squad is empty, records whether any member sees the
// target and changes state until ChooseGuardSquadState keeps the current one.
void UpdateGuardSquad(GuardSquad* self)
{
    s32 next;

    self->queued = 0;
    if (self->state != AGENT_SQUAD_STATE_EMPTY) {
        self->targetSeen = DoesAnyGuardSquadMemberSeeTarget(self);
        for (;;) {
            next = ChooseGuardSquadState(self);
            if (next == self->state) {
                break;
            }
            SetGuardSquadState(self, next);
        }
    }
}

// Chooses the squad's next state from whether any member sees the target: calm goes to alerted
// when one does (with an alarm sound when every member is of class 9), searching to alerted when
// one does or to calm when the members are done searching, and alerted back to searching when
// none does.
s32 ChooseGuardSquadState(GuardSquad* self)
{
    s32 state = self->state;
    s32 i;

    switch (state) {
    case AGENT_SQUAD_STATE_CALM:
        // Calm: alerted when a member sees the target, with the alarm sound (0x3F) when every
        // member is of class 9.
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

// True when some member sees the target (slot canSeeTarget); the squad then also records where
// the target is.
s32 DoesAnyGuardSquadMemberSeeTarget(GuardSquad* self)
{
    s32 i;
    for (i = 0; i < self->members.count; i++) {
        Agent* member = self->members.found[i];
        if (member->desc08()->canSeeTarget(member) != 0) {
            break;
        }
    }
    if (i >= self->members.count) {
        return 0;
    }
    PlacedObject* target = (PlacedObject*)GetGuardSquadTarget(self);
    if (target != 0) {
        self->lastSeenTargetPos = target->worldPos;
    }
    return 1;
}

// Whether the search is over: asks every member (slot answerSearchPoll). Any AGENT_SEARCH_OVER_NOW
// ends it at once; otherwise it is over unless some member is still searching.
s32 AreGuardSquadMembersDoneSearching(GuardSquad* self)
{
    s32 result = 1;
    for (s32 i = 0; i < self->members.count; i++) {
        Agent* member = self->members.found[i];
        s32 answer = member->desc08()->answerSearchPoll(member);
        switch (answer) {
        case AGENT_SEARCH_DONE: break;
        case AGENT_SEARCH_GOING_ON: result = 0; break;
        case AGENT_SEARCH_OVER_NOW: return 1;
        }
    }
    return result;
}

// Adds a state trigger to the squad's list of at most 4 unless it is already in it.
void AddGuardSquadStateTrigger(GuardSquad* self, StateTrigger* trigger)
{
    for (s32 i = 0; i < self->triggerCount; i++)
        if (trigger == self->triggers[i]) return;
    s32 n = self->triggerCount;
    if ((u32)n < 4) {
        s32 next = n + 1;
        self->triggers[n] = trigger;
        self->triggerCount = next;
    }
}

// Passes a mode to each of the squad's state triggers; SetGuardSquadState sends 0 on entering the
// alert, 1 on calm and 2 on empty.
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
void SetGuardSquadState(GuardSquad* self, s32 newState)
{
    if (self->state == newState)
        return;
    // Leaving the alert ends its sound level and gives each member a random delay before it loses
    // the target; leaving the search a random time before it gives the search up.
    switch (self->state) {
    case AGENT_SQUAD_STATE_ALERTED:
        RemoveSoundLevelAndRecompute((SoundLevelEntry*)self->alertSoundLevel);
        self->alertSoundLevel = 0;
        for (s32 i = 0; i < self->members.count; i++) {
            Agent* member = self->members.found[i];
            f32 delay = RandomFloatInRange(g_guardLoseTargetDelayRange[0], g_guardLoseTargetDelayRange[1]);
            member->loseTargetTime = g_gameClock.time + delay;
        }
        break;
    case AGENT_SQUAD_STATE_SEARCHING:
        for (s32 i = 0; i < self->members.count; i++) {
            f32 duration = RandomFloatInRange(g_guardSearchTimeRange[0], g_guardSearchTimeRange[1]);
            self->members.found[i]->searchEndTime = g_gameClock.time + duration;
        }
        break;
    }
    // Entering the alert pushes its sound level and tells the triggers; a member that sees the
    // target reacts at once, the others after a random delay. Entering the search hands out the
    // search spots.
    switch (newState) {
    case AGENT_SQUAD_STATE_ALERTED:
        self->alertSoundLevel = PushSoundLevel(0x6B);
        SetGuardSquadTriggerStates(self, 0);
        for (s32 i = 0; i < self->members.count; i++) {
            Agent* member = self->members.found[i];
            if (member->desc08()->canSeeTarget(member) != 0) {
                member->alertReactTime = g_gameClock.time;
            } else {
                f32 delay = RandomFloatInRange(g_guardAlertReactDelayRange[0], g_guardAlertReactDelayRange[1]);
                member->alertReactTime = g_gameClock.time + delay;
            }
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
    self->state = newState;
    self->stateSince = g_gameClock.time;
}

// The smaller of two counts.
static inline s32 MinOfCounts(s32 a, s32 b)
{
    return a < b ? a : b;
}

// Run on entering the search: sends the members to search spots. Each of the first members, as
// many as there are spot objects, takes the free spot nearest where the target was last seen
// (marked taken in a zeroed back-memory array) and faces along the spot's x axis; the rest stand
// at random on a ring around that point.
void AssignGuardSquadSearchSpots(GuardSquad* self)
{
    Vec4 offset;
    Mat3 rot;
    Vec4 pos;
    s32 i = 0;
    PushBackMemoryMark();
    s32* taken = (s32*)AllocateZeroedBackMemory(self->searchSpots.count * sizeof(s32));
    while (i < MinOfCounts(self->members.count, self->searchSpots.count)) {
        Agent* member = self->members.found[i];
        s32 best = -1;
        f32 bestDist = 3.4028235e+38f;
        for (s32 j = 0; j < self->searchSpots.count; j++) {
            if (taken[j] == 0) {
                GetObjectWorldPosition(self->searchSpots.found[j], &pos);
                f32 dist = Vu0::Distance(self->lastSeenTargetPos, pos);
                if (dist < bestDist) {
                    bestDist = dist;
                    best = j;
                }
            }
        }
        taken[best] = 1;
        Agent* spotObject = self->searchSpots.found[best];
        i++;
        GetObjectWorldPosition(spotObject, &member->searchSpot);
        GetObjectWorldRotation(spotObject, &rot);
        member->searchHeading = ArctangentOfRatio(rot.r[0].y, rot.r[0].x);
    }
    PopBackMemoryMark();
    // Members left over without a spot stand on a ring around where the target was last seen,
    // spread evenly (one step of 2 pi / members apart) from the target's direction of travel with
    // some jitter; the ring's circumference is the squad's size times g_guardSquadSearchSpacing,
    // so its radius is that over 2 pi, scaled at random.
    if (i != self->members.count) {
        f32 memberCount = (f32)self->members.count;
        f32 radius = memberCount * g_guardSquadSearchSpacing[0] * 0.15915494f;  // 1 / (2 pi)
        f32 step = 6.2831855f / memberCount;
        PlacedObject* target = (PlacedObject*)GetGuardSquadTarget(self);
        f32 heading;
        if (target != 0) {
            heading = ArctangentOfRatio(target->velocity.y, target->velocity.x);
        } else {
            heading = 0.0f;
        }
        for (; i < self->members.count; i++) {
            Agent* member = self->members.found[i];
            f32 jitter = RandomFloatInRange(g_guardSquadSearchAngleJitter[0], g_guardSquadSearchAngleJitter[1]);
            f32 angle = WrapAngle(heading + jitter * step);
            f32 radiusScale = RandomFloatInRange(g_guardSquadSearchRadiusScale.c[0], g_guardSquadSearchRadiusScale.c[1]);
            ComputePolarOffset((Vec3*)&offset, angle, radiusScale * radius, 0.0f);
            u128 spot = Vu0::Add(Vu0::Q(self->lastSeenTargetPos), Vu0::Q(offset));
            member->searchHeading = angle;
            Vu0::Q(member->searchSpot) = spot;
            heading = WrapAngle(heading + step);
        }
    }
}

LINKER_REMNANT(func_001CC3F8);
