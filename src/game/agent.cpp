// SPDX-License-Identifier: CC0-1.0
// The agent, the base of every guard: its state machine (patrol, search, notice, chase, attack, taunt,
// hurt, defeated and the states between), its paths and leaps, the clips that play its states and the
// markers in them, and its attacks. The squad it shares an alert with is in guard_squad.cpp.
#include "common.h"
#include "collider.h"
#include "class_id.h"
#include "assist_controller.h"
#include "game_clock.h"
#include "object_event.h"
#include "attack_kind.h"
#include "hit_kind.h"
#include "player_state.h"
#include "agent_state.h"
#include "game_progress.h"
#include "shapes.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "object_message.h"
#include "controllable.h"
#include "active_set_solver.h"
#include "decoy.h"
#include "guard_squad.h"
#include "patrol_stop.h"
#include "object_pool.h"
#include "animation.h"
#include "level_data_ids.h"
#include "pose_source.h"
#include "hit_request.h"
#include "anim_curve.h"
#include "object_finder.h"
#include "path_curve_object.h"
#include "point_object.h"
#include "transform_object.h"
#include "effect_spawner.h"
#include "object_link.h"
#include "functions/agent.h"
#include "functions/guard_squad.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/curve_segment.h"
#include "functions/effect_spawner.h"
#include "functions/signal_repeater.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/object_pool.h"
#include "functions/explosive_hat.h"
#include "functions/point_graph.h"
#include "functions/assist_controller.h"
#include "functions/controllable.h"
#include "functions/character.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/patrol_stop.h"
#include "functions/world_contacts.h"
#include "functions/collider_span.h"
#include "functions/player.h"
#include "functions/world.h"
#include "functions/placed_object.h"
#include "functions/arccosine.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_copy.h"
#include "functions/memory_set.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "libm.h"
#include "scaled_quadword.h"

// PlacedObject::flags: the state of the agent's walk after its patrol clip's point. It has arrived when
// it is at the point and the point rests, a pause on the route (ComputeFollowSteering).
#define AGENT_FOLLOW_STATE_BITS 0xC0000000
#define AGENT_FOLLOW_STATE_ARRIVED 0x40000000

// Agent::requestBits: what ApplyPendingAgentChanges does at the next update.
enum AgentRequestBit {
    AGENT_REQUEST_CHANGE_STATE = 1,     // change to requestedState
    AGENT_REQUEST_END_STATE_CLIP = 2,   // the state player ended: stop it
};

// The arguments of SCRIPT_EVENT_AGENT_STATE_CHANGED.
struct StateChangeArgs {
    s32* oldState;
    s32* newState;
};

ObjectLink g_agentLoadLinks[] = {
    { OBJECT_LINK_OPTIONAL, AGENT_PATROL_SHAPE_ID, offsetof(Agent, stateShapes[AGENT_STATE_PATROL].obj) }
};
ObjectLink g_agentStartLinks[] = {
    { OBJECT_LINK_OPTIONAL, AGENT_PATROL_CLIP, offsetof(Agent, patrolClip) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, HEAD_ID, offsetof(Agent, sightOrigin) }
};
PaddedQuadratic g_agentFlightTurnCurve = { { 1.0f, -1.0f, 0.0f } };
PaddedQuadratic g_agentHurtSteerCurve = { { 0.0f, 0.0f, 1.0f } };
PaddedQuadratic g_agentHurtTurnGains = { { 0.0f, 15.0f, 1.5f } };
PaddedQuadratic g_agentHurtSpinGains = { { 0.0f, 2.5f, 0.25f } };
f32 g_agentGoalReplanDistance = 40.0f;
f32 g_agentPathPointReachDistance = 50.0f;
f32 g_agentPathRebuildInterval = 0.5f;
PaddedQuadratic g_agentPitchDistanceCoefficients = { { 1.0f, -0.001f, 0.0f } };
ValueRange g_agentPitchDistanceLimits = { 0.25f, 1.0f };
PaddedQuadratic g_agentPitchHeightCoefficients = { { 0.0f, 0.005f, 0.0f } };
ValueRange g_agentPitchHeightLimits = { 0.0f, 1.0f };
f32 g_agentPitchScale = 1.0f;
PaddedQuadratic g_agentAttackBearingCurve = { { 0.0f, 0.005f, 0.0f } };
f32 g_agentLeadTime = 0.35f;
f32 g_agentDisabledContactFriction = 0.85f;
f32 g_agentDisabledContactBounce = 0.0f;
f32 g_agentHitVelocityBoost = 0.25f;
f32 g_agentHitMinUpSpeed = 700.0f;
f32 g_agentHitMaxSpeed = 1200.0f;

void InitAgent(Agent* self)
{
    InitCharacter(self);
    self->state = AGENT_STATE_NONE;
    self->pathGraphId = OBJECT_ID_NONE;
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_LEDGE_CLASS_MASK) | COLLIDER_FLAG_LEDGE_CLASS_NO_HANG;
    self->attackRange.hi = 300.0f;
    self->attackCooldownRange.lo = 0.2f;
    self->attackCooldownRange.hi = 0.5f;
    self->attackAngleLimit = DEGREES_TO_RADIANS(10.0f);
    self->attackRange.lo = 0.0f;
    s32 i;
    for (i = AGENT_STATE_COUNT - 1; i >= 0; i--) {
        self->stateClips[i].id = OBJECT_ID_NONE;
    }
    ValueRange* leapRange = &self->leapFractionRange;
    ValueRange* tauntDelays = &self->tauntDelayRange;
    s32 noShape = OBJECT_ID_NONE;
    for (i = AGENT_STATE_COUNT - 1; i >= 0; i--) {
        self->stateShapes[i].id = noShape;
    }
    self->defeatedFlagIndex = TakeFlagTableIndex(&g_flagTable);
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_LEDGE_CLASS_MASK) | COLLIDER_FLAG_LEDGE_CLASS_NO_HANG;
    self->usesStartPhase = 1;
    self->assignedTargetId = OBJECT_ID_NONE;
    self->chaseSpeedCurve.c[0] = 1.0f;
    self->coinDropCount = COIN_DROP_ASSISTED;
    SetControllableEnabled(self, 0);
    self->gravityScale = 1.5f;
    self->startPhase = -1.0f;
    self->leapFractionRange.lo = 1.0f;
    self->copySource = self;
    self->tauntTime = TIME_NEVER;
    self->loseTargetTime = TIME_NEVER;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE] = OBJECT_EVENT_FLAG_DAMAGE;
    leapRange->hi = 2.5f;
    self->tauntDelayRange.lo = 0.0f;
    tauntDelays->hi = 0.8f;
    self->clipBinding.key = OBJECT_ID_NONE;
    self->hitTurnFraction = 1.0f;
    self->fadesOut = 1;
    self->groundFriction = 1.25f;
    self->facesHits = 1;
}

void LoadAgent(Agent* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_agentLoadLinks), g_agentLoadLinks);
    ResolveAgentClips(self);
    ResolveAgentStateShapes(self);
}

// Copies another agent, but keeps its own squad and its own flag of being defeated.
void CopyAgent(Agent* self, Agent* source)
{
    s32 ownFlagIndex = self->defeatedFlagIndex;
    GuardSquad* ownSquad = self->squad;
    CopyControllable(self, source);
    self->defeatedFlagIndex = ownFlagIndex;
    self->squad = ownSquad;
    self->copySource = source;
}

// Finds the objects that the level names by id.
void PostLoadAgent(Agent* self)
{
    PostLoadPlacedObject(self);
    if (self->pathGraphId != OBJECT_ID_NONE) {
        self->pathGraph = (PointGraphObject*)FindNearestObjectById(self->world, self->pathGraphId, self);
    }
    if (self->assignedTargetId != OBJECT_ID_NONE) {
        PickAgentAssignedTarget(self);
    }
    if (self->hasHitEffectId != 0) {
        if (self->hitEffectId != OBJECT_ID_NONE) {
            self->hitEffect = (TriggeredEffect*)FindFirstObjectById(
                self->world, OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_UNATTACHED, self->hitEffectId, self);
        }
    } else {
        FindOrGroupTriggeredEffects(&self->hitEffect, self);
    }
}

void RemoveAgentFromParent(Agent* self)
{
    self->desc->removeFromParent(self);
}

// Finds the agent's parts, takes its first shape and enters its first state. A guard defeated on an earlier
// visit to the level leaves it at once.
void StartAgent(Agent* self)
{
    StartCharacter(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_agentStartLinks), g_agentStartLinks);
    // A guard without a squad gets one of its own
    if (!self->squad) {
        self->squad = CreateGuardSquad(self->world);
        AddGuardSquadMember(self->squad, self);
    }
    ResolveAgentClips(self);
    for (s32 i = 0; i < AGENT_STATE_COUNT; i++) {
        Collider* shape = (Collider*)self->stateShapes[i].obj;
        if (shape) {
            self->targetShape = shape;
            self->defaultShape = shape;
            self->descriptor()->copyMeshesInFrame(self, shape, 1);
            break;
        }
    }
    // The attack parts stay out of the world until an attack uses them
    for (s32 j = 0; j < self->attackPartCount; j++) {
        AgentAttackPart* attackPart = &self->attackParts[j];
        Collider* part = (Collider*)FindFirstObjectById(self->world,
                                                        OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_UNATTACHED,
                                                        attackPart->id, self);
        attackPart->part = part;
        if (part) {
            part->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
            attackPart->part->desc->removeFromParent(attackPart->part);
        }
    }
    if (self->hasProjectilePoolId != 0) {
        if (self->projectilePoolId != OBJECT_ID_NONE) {
            self->projectilePool =
                (ObjectPool*)FindFirstObjectById(self->world,
                                                 OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_UNATTACHED,
                                                 self->projectilePoolId, self);
        }
    } else {
        self->projectilePool =
            (ObjectPool*)FindFirstObjectOfClass(self->world, OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_UNATTACHED,
                                                CLASS_OBJECT_POOL, self);
    }
    SetCharacterGravityScale(self, self->gravityScale);
    ChangeAgentState(self, AGENT_STATE_DECIDE, NULL);
    if (TestFlagTableBit(&g_flagTable, self->defeatedFlagIndex)) {
        AppendQueuedCall(self->world, (QueuedCallFn)RemoveAgentFromParent, self, 0, 0);
    }
}

// Whether the agent makes no contact with a collider: its own projectiles and, once it is defeated, everything
// but the fixed ground it lies on.
s32 TestAgentIgnoresContact(Agent* self, Collider* other)
{
    if (TestCollidersIgnoreContact(self, other)) {
        return 1;
    }
    if (self->projectilePool && IsObjectInPool(self->projectilePool, other)) {
        return 1;
    }
    if (self->state == AGENT_STATE_DEFEATED && (other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED) == 0) {
        return 1;
    }
    return 0;
}

void RegisterAgent(Agent* self)
{
    RegisterControllable(self);
    if (self->squad) {
        AddGuardSquadMember(self->squad, self);
    }
}

void UnregisterAgent(Agent* self)
{
    UnregisterControllable(self);
    if (self->statePlayer) {
        StopAnimationPlayer(self->statePlayer);
        self->statePlayer = NULL;
    }
    if (self->patrolPlayer) {
        StopAnimationPlayer(self->patrolPlayer);
        self->patrolPlayer = NULL;
    }
    if (self->squad) {
        RemoveGuardSquadMember(self->squad, self);
    }
    self->requestBits = 0;
    self->pathValid = 0;
    self->nextAttackTime = 0.0f;
    self->leapLandTime = 0.0f;
    self->searchEndTime = TIME_NEVER;
    self->alertReactTime = TIME_NEVER;
    self->tauntTime = TIME_NEVER;
    self->loseTargetTime = TIME_NEVER;
}

// Drives the agent for one step of the physics: along its clip's own motion, in flight, on a leap, turning
// back to its heading while hurt, or on foot.
void StepAgent(Agent* self, f32 dt)
{
    if (self->followsClipMotion != 0) {
        Vec4 motion;
        Vec4 force;
        AnimationPlayer* player = self->statePlayer;
        PositionCurve* curve = player->anim->rootMotionTrack->pos;
        curve->vt->evaluate(curve, self, player->time, player->speed, 0, NULL, &motion);
        Vu0::Q(force) = Vu0::DivX(Vu0::Add(Vu0::Vec::Of(motion), Vu0::Vec::Of(self->headingVelocity)), Vu0::Vec::Scalar(dt)).q;
        Vu0::Q(force) = Vu0::RotateVecRows(self->headingMatrix, Vu0::Q(force));
        AddColliderForce(self, &force);
        TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnRamp);
    } else if (self->flies != 0) {
        // It flies the slower, the more it has to turn and, while it chases, as its curve of the
        // distance to the goal has it
        Vec4 steerVelocity;
        Mat3 backward;
        Mat3 scaledRot;
        f32 turnAngle = fabsf(Arccosine(Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->rot.r[0]), Vu0::Q(self->headingMatrix.r[0])))));
        f32 speedScale = g_unitRange.Limit(EvaluateQuadratic(g_agentFlightTurnCurve.c, turnAngle));
        if (self->state == AGENT_STATE_CHASE) {
            f32 goalDistance = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->snappedGoal), Vu0::Q(self->worldPos))));
            speedScale *= g_unitRange.Limit(EvaluateQuadratic(self->chaseSpeedCurve.c, goalDistance));
        }
        // headingVelocity points backward
        u128 scale = Vu0::Scalar(-speedScale);
        Vu0::Q(scaledRot.r[0]) = Vu0::MulX(Vu0::Q(self->worldRot.r[0]), scale);
        Vu0::Q(scaledRot.r[1]) = Vu0::MulX(Vu0::Q(self->worldRot.r[1]), scale);
        Vu0::Q(scaledRot.r[2]) = Vu0::MulX(Vu0::Q(self->worldRot.r[2]), scale);
        CopyBytes(&backward, &scaledRot, sizeof(Mat3));
        Vu0::Q(steerVelocity) = Vu0::Rotate(backward, Vu0::Q(self->headingVelocity));
        SteerColliderTowardPosition(self, NULL, NULL, &steerVelocity, self->velocitySpring->gains, dt);
        TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnRamp);
    } else if (g_gameClock.time < self->leapLandTime) {
        // On a leap it is held to a curve that ends at the landing point
        Vec4 curvePos;
        Vec4 curveVelocity;
        Vec4 force;
        f32 timeLeft = self->leapLandTime - g_gameClock.time;
        EvaluateHermiteVectorSegment(timeLeft, MinF(timeLeft, dt), 1.0f, &self->pos, &self->velocity,
                                     &self->leapEndPoint, &self->leapEndVelocity, &curvePos, &curveVelocity, NULL);
        Vu0::Q(force) = Vu0::DivX(Vu0::Sub(Vu0::Q(curveVelocity), Vu0::Q(self->velocity)), Vu0::Scalar(dt));
        ClampVectorLength(&force, &force, 20000.0f);
        AddColliderForce(self, &force);
        TurnColliderTowardRotation(self, dt, &self->headingMatrix, &self->turnRamp);
    } else if (self->state == AGENT_STATE_HURT && self->hurtSteers != 0) {
        // It turns back toward its heading, the harder the further the clip has played
        Vec4 spinGains;
        Vec4 turnGains;
        f32 clipProgress;
        AnimationPlayer* player = self->statePlayer;
        if (player) {
            clipProgress = player->time / player->anim->length;
        } else {
            clipProgress = 1.0f;
        }
        f32 strength = g_unitRange.Limit(EvaluateQuadratic(g_agentHurtSteerCurve.c, clipProgress));
        StoreScaledQuadword(&turnGains, strength, &g_agentHurtTurnGains);
        StoreScaledQuadword(&spinGains, strength, &g_agentHurtSpinGains);
        SteerColliderTowardRotation(self, &self->headingMatrix, &turnGains.x, &g_zeroVector, &spinGains.x, dt);
        AddColliderForce(self, &self->gravity);
    } else {
        StepCharacter(self, dt);
    }
}

// How far the agent has to turn to face its target, in radians.
f32 ComputeAgentTargetBearing(Agent* self)
{
    PlacedObject* target = self->descriptor()->selectTarget(self);
    if (!target) {
        return 0.0f;
    }
    Vec4 offset;
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(target->worldPos), Vu0::Q(self->worldPos));
    f32 targetAngle = ArctangentOfRatio(offset.y, offset.x);
    return WrapAngle(targetAngle - ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x));
}

// Turns the agent toward the heading, and toward the pitch if it flies.
void SetAgentFacingAngles(Agent* self, f32 heading, f32 pitch)
{
    if (IsAgentFacingBlocked(self)) {
        return;
    }
    self->heading = heading;
    self->pitch = pitch;
    if (self->flies != 0) {
        BuildYawPitchMatrix(heading, pitch, &self->headingMatrix);
    } else {
        BuildAxisAngleMatrix(&g_unitZVector, heading, &self->headingMatrix);
    }
}

// Changes state until the agent is content with the one it is in.
void SettleAgentState(Agent* self)
{
    if (self->stateLocked != 0) {
        return;
    }
    if (self->stateForced != 0) {
        return;
    }
    if (g_player && g_player->stunActive != 0) {
        return;
    }
    for (;;) {
        s32 chosen = self->descriptor()->chooseState(self);
        if (chosen == self->state) {
            break;
        }
        ChangeAgentState(self, chosen, NULL);
    }
}

// Walks after the point its patrol clip moves along. The clip is played at the speed that suits the walk, so
// that the point waits for an agent that falls behind.
void SteerAgentAlongPatrolClip(Agent* self)
{
    f32 heading;
    f32 pitch = 0.0f;
    f32 speed;

    ComputeFollowSteering(g_gameClock.dt, self->heading, self, NULL, NULL, &heading, self->flies ? &pitch : NULL, &speed);
    f32 walkSpeed = Vu0::ToFloat(Vu0::Length(Vu0::Q(self->headingVelocity)));
    if (speed > 0.0001f && walkSpeed > 0.0001f) {
        self->patrolPlayer->speed *= walkSpeed / speed;
    }
    SetAgentFacingAngles(self, heading, pitch);
}

void UpdateAgent(Agent* self, f32 dt)
{
    UpdateCharacter(self, dt);
    if (self->repicksAssignedTarget != 0) {
        PickAgentAssignedTarget(self);
    }
    // Until its squad is alerted, an agent that sees the player's decoy goes for that
    BaseObject* decoy = self->decoyTarget;
    if (!decoy) {
        if (self->squad->state != GUARD_SQUAD_STATE_ALERTED) {
            Player* target = (Player*)self->descriptor()->selectTarget(self);
            if (target && target == g_player && target->decoy && IsObjectAttached(target->decoy)) {
                SetAgentDecoyTarget(self, g_player->decoy);
                if (self->descriptor()->canSeeTarget(self) == 0) {
                    SetAgentDecoyTarget(self, NULL);
                } else {
                    for (s32 i = 0; i < self->squad->members.count; i++) {
                        if (self->squad->members.found[i] != self) {
                            // Bug: sets its own target again, not that of the other guard.
                            SetAgentDecoyTarget(self, g_player->decoy);
                        }
                    }
                }
            }
        }
    } else if (!IsObjectAttached((Collider*)decoy) || self->squad->state != GUARD_SQUAD_STATE_ALERTED) {
        SetAgentDecoyTarget(self, NULL);
    }
    if (self->loopsUntilLanding != 0 && FindColliderFloorContact(self, 0, NULL)) {
        self->descriptor()->landLeap(self);
    }
    ApplyPendingAgentChanges(self);
    SettleAgentState(self);
    // The heading velocity is the clip's own motion, reversed
    AnimationPlayer* player = self->statePlayer;
    if (player && player->anim->rootMotionTrack) {
        PositionCurve* curve = player->anim->rootMotionTrack->pos;
        if (curve) {
            curve->vt->evaluate(curve, self, player->time, player->speed, 0, NULL, &self->headingVelocity);
            Vec4 reverse;
            Vu0::Q(reverse) = Vu0::FromFloat(-1.0f);
            Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(self->headingVelocity), Vu0::Q(reverse));
        } else {
            self->headingVelocity = g_zeroVector;
        }
    } else {
        self->headingVelocity = g_zeroVector;
    }
    self->descriptor()->updateGoal(self, 0);
    self->descriptor()->updateState(self);
    if (self->squad) {
        QueueGuardSquadUpdate(self->squad);
    }
    DeliverAgentAttackHits(self);
    // Tilt with the floor
    if (self->alignsToFloor != 0) {
        Vec4 up;
        Mat3 headingTurn;
        Mat3 floorTilt;
        s32 floorSide;
        BodyContact* floor = FindColliderFloorContact(self, 0, &floorSide);
        if (floor) {
            Vec4 sideSignCopy;
            u128 sideSign = Vu0::LoadX(g_contactSideSigns[floorSide]);
            Vu0::Q(up) = Vu0::MulX(Vu0::Q(floor->normal), sideSign);
            Vu0::Q(sideSignCopy) = sideSign;
        } else {
            up = g_unitZVector;
        }
        BuildAxisAngleMatrix(&g_unitZVector, self->heading, &headingTurn);
        BuildShortestArcRotation(&g_unitZVector, &up, &floorTilt);
        self->headingMatrix = MulRotation(floorTilt, headingTurn);
    }
    ResetRootRestFrames(self);
    self->usesStartPhase = 0;
}

// The state the agent should be in, from the one it is in and its squad's: with a calm squad it goes back to
// its patrol, with a searching one to its search spot, and with an alerted one it notices the target and
// chases it. It reacts to a change of its squad only after a delay of its own.
s32 ChooseAgentState(Agent* self)
{
    s32 next = self->state;
    s32 squadState = GetAgentSquadState(self);

    if (self->tauntTime < g_gameClock.time && self->state != AGENT_STATE_DEFEATED && self->state != AGENT_STATE_HURT
        && self->stateClips[AGENT_STATE_TAUNT].obj) {
        next = AGENT_STATE_TAUNT;
    } else {
        switch (self->state) {
        case AGENT_STATE_DECIDE:
            switch (squadState) {
            case GUARD_SQUAD_STATE_SEARCHING:
                next = AGENT_STATE_GO_TO_SEARCH;
                break;
            case GUARD_SQUAD_STATE_CALM:
                next = AGENT_STATE_RETURN;
                break;
            case GUARD_SQUAD_STATE_ALERTED:
                next = AGENT_STATE_NOTICE;
                break;
            }
            break;
        case AGENT_STATE_PATROL:
            switch (squadState) {
            case GUARD_SQUAD_STATE_SEARCHING:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_GO_TO_SEARCH;
                }
                break;
            case GUARD_SQUAD_STATE_CALM:
                if (self->patrolPlayer) {
                    if ((self->flags & AGENT_FOLLOW_STATE_BITS) == AGENT_FOLLOW_STATE_ARRIVED) {
                        next = AGENT_STATE_IDLE;
                    }
                } else {
                    next = AGENT_STATE_IDLE;
                }
                break;
            case GUARD_SQUAD_STATE_ALERTED:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_NOTICE;
                }
                break;
            }
            break;
        case AGENT_STATE_IDLE:
            switch (squadState) {
            case GUARD_SQUAD_STATE_SEARCHING:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_GO_TO_SEARCH;
                }
                break;
            case GUARD_SQUAD_STATE_CALM:
                if (self->patrolPlayer && (self->flags & AGENT_FOLLOW_STATE_BITS) == 0) {
                    next = AGENT_STATE_PATROL;
                }
                break;
            case GUARD_SQUAD_STATE_ALERTED:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_NOTICE;
                }
                break;
            }
            break;
        case AGENT_STATE_PATROL_ACTION:
            switch (squadState) {
            case GUARD_SQUAD_STATE_CALM:
                break;
            case GUARD_SQUAD_STATE_SEARCHING:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_GO_TO_SEARCH;
                }
                break;
            case GUARD_SQUAD_STATE_ALERTED:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_NOTICE;
                }
                break;
            }
            break;
        case AGENT_STATE_GO_TO_SEARCH:
            switch (squadState) {
            case GUARD_SQUAD_STATE_SEARCHING:
                if (HasAgentReachedPathEnd(self)) {
                    next = AGENT_STATE_SEARCH;
                }
                break;
            case GUARD_SQUAD_STATE_CALM:
                next = AGENT_STATE_GIVE_UP_SEARCH;
                break;
            case GUARD_SQUAD_STATE_ALERTED:
                next = AGENT_STATE_NOTICE;
                break;
            }
            break;
        case AGENT_STATE_SEARCH:
            switch (squadState) {
            case GUARD_SQUAD_STATE_CALM:
                if (self->searchEndTime < g_gameClock.time) {
                    next = AGENT_STATE_GIVE_UP_SEARCH;
                }
                break;
            case GUARD_SQUAD_STATE_SEARCHING:
                if (self->pathValid == 0) {
                    next = AGENT_STATE_GO_TO_SEARCH;
                }
                break;
            case GUARD_SQUAD_STATE_ALERTED:
                next = AGENT_STATE_NOTICE;
                break;
            }
            break;
        case AGENT_STATE_RETURN:
            switch (squadState) {
            case GUARD_SQUAD_STATE_CALM:
                if (HasAgentReachedPathEnd(self)) {
                    next = AGENT_STATE_PATROL;
                }
                break;
            case GUARD_SQUAD_STATE_SEARCHING:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_GO_TO_SEARCH;
                }
                break;
            case GUARD_SQUAD_STATE_ALERTED:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_NOTICE;
                }
                break;
            }
            break;
        case AGENT_STATE_GIVE_UP_SEARCH:
            switch (squadState) {
            case GUARD_SQUAD_STATE_SEARCHING:
                next = AGENT_STATE_GO_TO_SEARCH;
                break;
            case GUARD_SQUAD_STATE_CALM:
                if (!self->statePlayer) {
                    next = AGENT_STATE_RETURN;
                }
                break;
            case GUARD_SQUAD_STATE_ALERTED:
                if (self->alertReactTime < g_gameClock.time) {
                    next = AGENT_STATE_NOTICE;
                }
                break;
            }
            break;
        case AGENT_STATE_LOSE_TARGET:
        case AGENT_STATE_TAUNT:
        case AGENT_STATE_HURT:
            if (!self->statePlayer) {
                next = AGENT_STATE_DECIDE;
            }
            break;
        case AGENT_STATE_CHASE:
            switch (squadState) {
            case GUARD_SQUAD_STATE_CALM:
            case GUARD_SQUAD_STATE_SEARCHING:
                if (self->loseTargetTime < g_gameClock.time) {
                    next = AGENT_STATE_LOSE_TARGET;
                }
                break;
            case GUARD_SQUAD_STATE_ALERTED:
                if (!self->statePlayer) {
                    next = AGENT_STATE_FACE_TARGET;
                } else if (self->stateClips[AGENT_STATE_ATTACK].obj && self->descriptor()->canAttackTarget(self) != 0) {
                    next = AGENT_STATE_ATTACK;
                } else if (HasAgentReachedPathEnd(self) && self->stateClips[AGENT_STATE_FACE_TARGET].obj) {
                    next = AGENT_STATE_FACE_TARGET;
                }
                break;
            }
            break;
        case AGENT_STATE_FACE_TARGET:
            switch (squadState) {
            case GUARD_SQUAD_STATE_CALM:
            case GUARD_SQUAD_STATE_SEARCHING:
                if (self->loseTargetTime < g_gameClock.time) {
                    next = AGENT_STATE_LOSE_TARGET;
                }
                break;
            case GUARD_SQUAD_STATE_ALERTED:
                if (self->stateClips[AGENT_STATE_ATTACK].obj && self->descriptor()->canAttackTarget(self) != 0) {
                    next = AGENT_STATE_ATTACK;
                } else if (self->pathValid == 0 && self->stateClips[AGENT_STATE_CHASE].obj) {
                    next = AGENT_STATE_CHASE;
                }
                break;
            }
            break;
        case AGENT_STATE_ATTACK:
            switch (squadState) {
            case GUARD_SQUAD_STATE_CALM:
            case GUARD_SQUAD_STATE_SEARCHING:
                if (self->loseTargetTime < g_gameClock.time) {
                    next = AGENT_STATE_LOSE_TARGET;
                }
                break;
            case GUARD_SQUAD_STATE_ALERTED:
                if (!self->statePlayer) {
                    next = AGENT_STATE_CHASE;
                }
                break;
            }
            break;
        case AGENT_STATE_NOTICE:
            if (!self->statePlayer) {
                next = AGENT_STATE_CHASE;
            }
            break;
        }
    }
    return next;
}

// Sets the point the agent heads for. A path it has stays good until the goal has moved more than
// g_agentGoalReplanDistance from the path's end.
void SetAgentGoalPoint(Agent* self, Vec4* point)
{
    Vec4 snapped;
    self->goalPoint = *point;
    snapped = self->goalPoint;
    if (self->pathGraph) {
        SnapPointToPointGraphObject(self->pathGraph, &snapped, &snapped);
    }
    if (self->pathValid != 0) {
        u128 offset = Vu0::Sub(Vu0::Q(self->snappedGoal), Vu0::Q(snapped));
        s32 movedAway = g_agentGoalReplanDistance < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(offset, offset)));
        if (movedAway) {
            self->pathValid = 0;
        }
    }
    if (self->pathValid == 0) {
        self->snappedGoal = snapped;
    }
}

s32 HasAgentReachedPathEnd(Agent* self)
{
    return self->pathValid != 0 && self->pathIndex == self->pathCount;
}

// Whether a leap may land on the collider: anything solid, or a liquid that carries what is in it, but no
// living thing.
s32 IsAgentLandingSurface(void* context, Collider* candidate)
{
    if ((candidate->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) != 0) {
        if ((candidate->desc->flags & CLASS_FLAG_LIQUID_VOLUME) == 0) {
            return 0;
        }
        if (candidate->buoyancyFactor == 0.0f) {
            return 0;
        }
    }
    if (IsObjectOfKind(candidate->root, CLASS_CONTROLLABLE) || IsObjectOfKind(candidate->root, CLASS_BEE)
        || IsObjectOfKind(candidate->root, CLASS_RAT)) {
        return 0;
    }
    return 1;
}

// Whether two points are within reach of each other in the ground plane (x and y).
static inline s32 IsNearPoint(Vu0::Vec a, Vu0::Vec b, f32 reach)
{
    return Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(a, b), Vu0::Sub(a, b)))) < reach;
}

// Plans the path to the goal, every g_agentPathRebuildInterval or at once if there is none: the length of a
// leap toward it, or a route through the path graph, or a straight line where there is no route. A route
// of more points than pathPoints holds is cut short; a later one goes on from there.
void BuildAgentPath(Agent* self)
{
    if (self->pathValid != 0) {
        if (!(g_agentPathRebuildInterval < g_gameClock.time - self->pathBuiltTime)) {
            return;
        }
    }
    if (self->leapActive != 0) {
        // The leap lands on the path graph, no nearer than half its length
        self->pathCount = 2;
        u128 start = Vu0::Q(self->worldPos);
        Vu0::Q(self->pathPoints[0]) = start;
        f32 leapLength = fabsf(self->leapSpan);
        u128 goal = Vu0::Q(self->snappedGoal);
        f32 goalDistance = Vu0::ToFpuFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(goal, start), Vu0::Sub(goal, start))));
        Vec4 leapEnd;
        if (leapLength < goalDistance) {
            f32 fraction = leapLength / goalDistance;
            Vu0::Q(leapEnd) = Vu0::MulXSum(goal, Vu0::Scalar(fraction), start, Vu0::Scalar(1.0f - fraction));
        } else {
            Vu0::Q(leapEnd) = goal;
        }
        Vec4 snappedEnd;
        if (self->pathGraph) {
            SnapPointToPointGraphObject(self->pathGraph, &leapEnd, &snappedEnd);
        } else {
            snappedEnd = leapEnd;
        }
        f32 reach = MinF(leapLength, goalDistance) * 0.5f;
        Vec4 landing = snappedEnd;
        while (IsNearPoint(Vu0::Vec::Of(landing), Vu0::Vec::Of(self->worldPos), reach)) {
            f32 longer = leapLength + 100.0f;
            leapLength = MinF(longer, goalDistance);
            f32 fraction = leapLength / goalDistance;
            Vu0::Q(landing) = Vu0::MulXSum(Vu0::Q(self->snappedGoal), Vu0::Scalar(fraction),
                                           Vu0::Q(self->worldPos), Vu0::Scalar(1.0f - fraction));
            SnapPointToPointGraphObject(self->pathGraph, &landing, &landing);
        }
        // The floor there, as high as the agent then stands
        PushBackMemoryMark();
        Vec4 probeBelow;
        Vec4 probeAbove;
        ColliderSpan span;
        s32 foundCount;
        Collider** found;
        Vu0::Set(probeBelow, Vu0::MulAddX(Vu0::Q(landing), Vu0::Q(g_unitZVector), Vu0::Scalar(-500.0f)));
        Vu0::Set(probeAbove, Vu0::MulAddX(Vu0::Q(landing), Vu0::Q(g_unitZVector), Vu0::Scalar(500.0f)));
        GatherCollidersInBox(self->world, self, &probeBelow, &probeAbove, IsAgentLandingSurface, self, &foundCount, &found);
        if (FindFirstColliderOnSegment(NEAREST_SPAN_LEAVING, &probeAbove, &probeBelow, foundCount, found, &span)) {
            f32 footHeight = -self->mesh.verts[self->probeIndex].z - 1.0f;
            if (self->contactsDisabled != 0) {
                footHeight += self->probeDepth;
            }
            Vu0::Q(landing) = Vu0::MulAddX(Vu0::Q(span.point[0]), Vu0::Q(g_unitZVector), Vu0::Scalar(footHeight));
        }
        PopBackMemoryMark();
        self->pathPoints[1] = landing;
    } else {
        self->pathCount = 0;
        if (self->pathGraph) {
            self->pathCount = FindPointGraphObjectPath(self->pathGraph, &self->worldPos, &self->snappedGoal,
                                                 ARRAY_COUNT(self->pathPoints), self->pathPoints);
        }
        if (self->pathCount == 0) {
            self->pathCount = 2;
            self->pathPoints[0] = self->worldPos;
            self->pathPoints[1] = self->snappedGoal;
        }
    }
    self->pathIndex = 0;
    self->pathValid = 1;
    self->pathBuiltTime = g_gameClock.time;
}

// Turns the agent toward the next point of its path, or on past the last one. A flying agent also pitches up
// or down, the more the further the goal is above or below it, but less when the goal is far off.
void FaceAgentAlongPath(Agent* self)
{
    self->descriptor()->buildPath(self);

    for (;;) {
        if (self->pathIndex >= self->pathCount) {
            break;
        }
        s32 i = self->pathIndex;
        u128 offset = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->pathPoints[i]));
        s32 outOfReach = g_agentPathPointReachDistance < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(offset, offset)));
        if (outOfReach) {
            break;
        }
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
    if (Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(dir), Vu0::Q(dir)))) > 1.0f) {
        yaw = ArctangentOfRatio(dir.y, dir.x);
    } else {
        yaw = self->heading;
    }
    f32 pitch;
    if (self->flies == 0) {
        pitch = 0.0f;
    } else {
        u128 toGoal = Vu0::Sub(Vu0::Q(self->snappedGoal), Vu0::Q(self->worldPos));
        f32 goalDistance = Vu0::ToFpuFloat(Vu0::Sqrt(Vu0::DotXY(toGoal, toGoal)));
        f32 height = self->snappedGoal.z - self->worldPos.z;
        switch (self->state) {
        case AGENT_STATE_GO_TO_SEARCH:
        case AGENT_STATE_SEARCH:
        case AGENT_STATE_NOTICE:
        case AGENT_STATE_TAUNT:
        case AGENT_STATE_CHASE:
        case AGENT_STATE_FACE_TARGET:
        case AGENT_STATE_ATTACK:
        case AGENT_STATE_SCRIPTED:
            height += self->pitchAimLift;
            break;
        }
        f32 distanceFactor =
            g_agentPitchDistanceLimits.Limit(EvaluateQuadratic(g_agentPitchDistanceCoefficients.c,
                                                               goalDistance));
        f32 heightFactor = g_agentPitchHeightLimits.Limit(EvaluateQuadratic(g_agentPitchHeightCoefficients.c, fabsf(height)));
        pitch = distanceFactor * heightFactor * g_agentPitchScale;
        if (height < 0.0f) {
            pitch = -pitch;
        }
    }
    SetAgentFacingAngles(self, yaw, pitch);
}

void FaceAgentTowardGoalPoint(Agent* self)
{
    f32 heading;
    f32 pitch;
    ConvertOffsetToSpherical(&self->goalPoint, &self->worldPos, &heading, &pitch, NULL);
    SetAgentFacingAngles(self, heading, pitch);
}

// Keeps the goal of the agent's state: its target when it is after one; and, set on entering the state, its
// patrol route, or its starting point without one, when it goes back, and its search spot when it searches.
void UpdateAgentGoal(Agent* self, s32 onEntry)
{
    Vec4 goal;
    switch (self->state) {
    case AGENT_STATE_NOTICE:
    case AGENT_STATE_TAUNT:
    case AGENT_STATE_CHASE:
    case AGENT_STATE_FACE_TARGET:
    case AGENT_STATE_ATTACK: {
        PlacedObject* target = self->descriptor()->selectTarget(self);
        if (target) {
            SetAgentGoalPoint(self, &target->worldPos);
        }
        break;
    }
    case AGENT_STATE_RETURN:
        if (onEntry != 0) {
            if (self->patrolClip) {
                switch (self->patrolReturnMode) {
                case AGENT_PATROL_RETURN_NEAREST:
                    FindNearestAnimationPathTime(self->patrolClip, self, self->patrolSavedTime, &self->worldPos,
                                                 &self->patrolResumeTime, &goal, NULL);
                    break;
                case AGENT_PATROL_RETURN_WHERE_LEFT: {
                    self->patrolResumeTime = self->patrolSavedTime;
                    PositionCurve* curve = FindAnimationTrackForObject(self->patrolClip, self)->pos;
                    curve->vt->evaluate(curve, self, self->patrolResumeTime, 1.0f, 0, &goal, NULL);
                    break;
                }
                }
                self->patrolSavedSpeed = 1.0f;
            } else {
                goal = self->initialPos;
            }
            SetAgentGoalPoint(self, &goal);
        }
        break;
    case AGENT_STATE_GO_TO_SEARCH:
        if (onEntry != 0) {
            SetAgentGoalPoint(self, &self->searchSpot);
        }
        break;
    }
}

// Script property getter: whether the agent is on the last two legs of its path.
void StoreAgentNearPathEnd(Agent* self, s32* out)
{
    if (self->pathValid && self->pathIndex >= self->pathCount - 2) {
        *out = 1;
        return;
    }
    *out = 0;
}

// Plays the animation of the patrol stop, with the agent in the place of the stop. The animation does not
// place the agent; the agent walks after it (UpdateAgentState).
void PlayAgentPatrolStopAnimation(Agent* self)
{
    PatrolStop* patrolStop = self->patrolStop;
    if (patrolStop->animation) {
        TargetBinding binding;
        binding.key = patrolStop->id;
        binding.object = self;
        CreateAnimationPlayer(patrolStop->animation, self, 1, &binding, ANIMATION_PLAYER_FOLLOW_CURVES,
                              &self->patrolPlayer, 0.0f, 1.0f);
        AddAnimationPlayerListener(self->patrolPlayer, self->patrolStop);
        PoseSource* source = FindAnimationPlayerPoseSource(self->patrolPlayer, GetEffectiveObjectId(self));
        if (source == self->positionSource) {
            source->positionMode = POSE_SOURCE_MODE_SELF_DRIVEN;
        }
        if (source == self->rotationSource) {
            source->rotationMode = POSE_SOURCE_MODE_SELF_DRIVEN;
        }
    }
}

// Turns the agent the way its state wants: after its patrol, along its path or at its goal.
void UpdateAgentState(Agent* self)
{
    self->descriptor()->selectTarget(self);
    switch (self->state) {
    case AGENT_STATE_DECIDE:
    case AGENT_STATE_HURT:
        break;
    case AGENT_STATE_PATROL:
    case AGENT_STATE_IDLE:
        if (HasSelfDrivenPoseSource(self)) {
            SteerAgentAlongPatrolClip(self);
        }
        break;
    case AGENT_STATE_PATROL_ACTION:
        if (self->patrolPlayer) {
            f32 heading;
            f32 pitch = 0.0f;
            f32 speed;
            ComputeFollowSteering(g_gameClock.dt, self->heading, self, NULL, NULL, &heading, self->flies ? &pitch : NULL, &speed);
            SetAgentFacingAngles(self, heading, pitch);
        }
        QueuePatrolStopGroupUpdate(self->patrolStop->group);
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

// Moves the agent to a state, which plays clip in place of its own unless that is null.
void ChangeAgentState(Agent* self, s32 state, Animation* clip)
{
    self->requestBits &= ~AGENT_REQUEST_CHANGE_STATE;
    if (self->state == state) {
        return;
    }
    s32 oldState = self->state;
    self->descriptor()->leaveState(self, state, clip);
    self->state = state;
    self->stateTime = g_gameClock.time;
    self->descriptor()->enterState(self, oldState, clip);
    StateChangeArgs args;
    args.oldState = &oldState;
    args.newState = &self->state;
    TriggerScriptEvent(self, SCRIPT_EVENT_AGENT_STATE_CHANGED, 2, &args);
}

// Moves the agent to a state and keeps it there; AGENT_STATE_NONE lets it choose for itself again.
void ForceAgentState(Agent* self, s32 state, Animation* clip)
{
    if (state == AGENT_STATE_NONE) {
        self->stateForced = 0;
    } else {
        self->stateForced = 1;
        ChangeAgentState(self, state, clip);
    }
}

void LeaveAgentState(Agent* self, s32 nextState)
{
    // A clip of the same group goes on from here
    if (self->statePlayer) {
        self->lastClipPhase = self->statePlayer->time / self->statePlayer->anim->length;
    }
    self->followsClipMotion = 0;
    self->facingLocked = 0;
    self->stateLocked = 0;
    self->loopsUntilLanding = 0;
    for (s32 i = 0; i < self->attackPartCount; i++) {
        // Bug: does not test for a part that StartAgent did not find.
        self->attackParts[i].part->desc->removeFromParent(self->attackParts[i].part);
    }
    switch (self->state) {
    case AGENT_STATE_PATROL:
        // Remember where the patrol is left. Idle keeps the clip playing
        if (self->patrolPlayer && nextState != AGENT_STATE_IDLE) {
            self->patrolSavedTime = self->patrolPlayer->time;
            self->patrolSavedSpeed = self->patrolPlayer->speed;
            StopAnimationPlayer(self->patrolPlayer);
            self->patrolPlayer = NULL;
        }
        break;
    case AGENT_STATE_PATROL_ACTION:
        // Hand the stop back; the patrol goes on from where it was reached
        if (self->patrolPlayer) {
            StopAnimationPlayer(self->patrolPlayer);
            self->patrolPlayer = NULL;
        }
        self->patrolStop->desc->removeListener(self->patrolStop, self);
        SetPatrolStopState(self->patrolStop, PATROL_STOP_OFF);
        self->patrolStop = NULL;
        if (nextState == AGENT_STATE_PATROL) {
            self->patrolResumeTime = self->patrolSavedTime;
        }
        break;
    case AGENT_STATE_ATTACK:
        self->nextAttackTime = g_gameClock.time + self->attackCooldownRange.Random();
        break;
    case AGENT_STATE_DEFEATED:
        // Brought back to life
        self->state = nextState;
        InitContactPairFlags(g_currentWorld, self);
        // fall through
    case AGENT_STATE_HURT:
        self->contactsDisabled = 0;
        break;
    case AGENT_STATE_LOSE_TARGET:
        self->loseTargetTime = TIME_NEVER;
        break;
    }
    if (self->statePlayer) {
        StopAnimationPlayer(self->statePlayer);
        self->statePlayer = NULL;
        self->requestBits &= ~AGENT_REQUEST_END_STATE_CLIP;
    }
}

void EnterAgentState(Agent* self, s32 previousState, Animation* clipOverride)
{
    Animation* clip;

    if (clipOverride) {
        clip = clipOverride;
    } else {
        clip = (Animation*)self->stateClips[self->state].obj;
    }
    Collider* shape = (Collider*)self->stateShapes[self->state].obj;
    if (!shape) {
        shape = self->defaultShape;
    }
    SetCharacterTargetShape(self, shape, 0);
    self->descriptor()->updateGoal(self, 1);

    switch (self->state) {
    case AGENT_STATE_IDLE:
        if (self->patrolPlayer) {
            SetAnimationPlayerSpeed(self->patrolPlayer, 1.0f);
        } else {
            SetAgentFacingAngles(self, self->initialAngles.z, 0.0f);
        }
        break;
    case AGENT_STATE_PATROL_ACTION:
        // A stop that waits for the others of its group plays its animation when they are all ready
        // (HandleAgentNotification)
        if (self->patrolStop->state == PATROL_STOP_ON) {
            PlayAgentPatrolStopAnimation(self);
        }
        break;
    case AGENT_STATE_PATROL:
        // The clip moves the point, not the agent, which walks after it (SteerAgentAlongPatrolClip)
        if (self->patrolClip && previousState != AGENT_STATE_IDLE) {
            CreateAnimationPlayerForObject(self->patrolClip, self, self->patrolResumeTime, self->patrolSavedSpeed,
                                           ANIMATION_PLAYER_FOLLOW_CURVES, &self->patrolPlayer);
            PoseSource* source = FindAnimationPlayerPoseSource(self->patrolPlayer, GetEffectiveObjectId(self));
            if (source == self->positionSource) {
                source->positionMode = POSE_SOURCE_MODE_SELF_DRIVEN;
            }
            if (source == self->rotationSource) {
                source->rotationMode = POSE_SOURCE_MODE_SELF_DRIVEN;
            }
        }
        break;
    case AGENT_STATE_DEFEATED: {
        Vec4 dropPoint;
        s32 count;
        BaseObject** stops;
        TransformPointBetweenFrames(self, NULL, &self->coinDropOffset, &dropPoint);
        DropRewardPickups(&g_assistController, &dropPoint, self->coinDropCount, self->coinDropSkipsAssist);
        InitContactPairFlags(g_currentWorld, self);
        // The other guards no longer wait for it at the stops of its patrol
        if (self->patrolClip) {
            PushBackMemoryMark();
            s32 i = 0;
            GatherAnimationEventObjects(self->patrolClip, self, &count, &stops);
            while (i < count) {
                PatrolStop* stop = (PatrolStop*)stops[i++];
                RemovePatrolStopFromGroup(stop->group, stop);
            }
            PopBackMemoryMark();
        }
        SetFlagTableBit(&g_flagTable, self->defeatedFlagIndex);
        if (self->target) {
            self->target->desc->removeListener(self->target, self);
            self->target = NULL;
        }
        if (self->fadesOut != 0) {
            f32 fadeDelay = self->fadeDelay;
            if (clip) {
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
        self->searchEndTime = TIME_NEVER;
        SetAgentFacingAngles(self, self->searchHeading, 0.0f);
        break;
    case AGENT_STATE_NOTICE:
        self->alertReactTime = TIME_NEVER;
        break;
    case AGENT_STATE_TAUNT:
        self->tauntTime = TIME_NEVER;
        break;
    }

    if (clip) {
        f32 phase;
        // A clip of the same group as the last one starts as far through as that one was
        if (self->state == AGENT_STATE_IDLE && self->usesStartPhase != 0) {
            f32 startPhase = self->startPhase;
            phase = (startPhase >= 0.0f) ? startPhase : RandomFloatInRange(0.0f, 1.0f);
        } else {
            Animation* lastClip = self->lastClip;
            if (!lastClip) {
                phase = 0.0f;
            } else if (clip == lastClip) {
                phase = self->lastClipPhase;
            } else {
                phase = 0.0f;
                for (s32 i = 0; i < self->clipGroupCount; i++) {
                    AgentClipGroup* group = &self->clipGroups[i];
                    u32 j;
                    for (j = 0; j < AGENT_CLIP_GROUP_ID_COUNT; j++) {
                        if (self->lastClip->id == group->ids[j]) {
                            break;
                        }
                    }
                    if (j < AGENT_CLIP_GROUP_ID_COUNT) {
                        for (j = 0; j < AGENT_CLIP_GROUP_ID_COUNT; j++) {
                            if (clip->id == group->ids[j]) {
                                break;
                            }
                        }
                        if (j < AGENT_CLIP_GROUP_ID_COUNT) {
                            phase = self->lastClipPhase;
                            break;
                        }
                    }
                }
            }
        }
        s32 playMode = (phase != 0.0f) ? ANIMATION_PLAYER_FOLLOW_CURVES | ANIMATION_PLAYER_SEEK_EVENTS
            : ANIMATION_PLAYER_FOLLOW_CURVES;
        if (previousState == AGENT_STATE_DEFEATED) {
            playMode |= ANIMATION_PLAYER_FORCE_POSES;
        }
        if (self->clipBinding.key == OBJECT_ID_NONE || !self->clipBinding.object) {
            CreateAnimationPlayerForObject(clip, self, phase * clip->length, 1.0f, playMode, &self->statePlayer);
        } else {
            CreateAnimationPlayer(clip, self, 1, &self->clipBinding, playMode, &self->statePlayer, phase * clip->length, 1.0f);
        }
        self->lastClip = clip;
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

s32 GetAgentSquadState(Agent* self)
{
    if (!self->squad) {
        return GUARD_SQUAD_STATE_EMPTY;
    }
    return self->squad->state;
}

// Takes a hit, unless it is immune or its own projectile made it: the agent turns to face where the hit
// came from, is hurt or defeated, and has its hit effects spawned.
s32 HandleAgentObjectEvent(Agent* self, ObjectEvent* ev)
{
    ObjectMessage msg; // the spawn message, and then the HitNotice
    if (self->immuneToHits != 0) {
        return 1;
    }
    if (self->projectilePool && (ev->source->desc->flags & CLASS_FLAG_COLLIDER) != 0
        && IsObjectInPool(self->projectilePool, (Collider*)ev->source)) {
        return 1;
    }
    s32 handled = HandleColliderObjectEvent(self, ev);
    if (handled == 0 || (ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) == 0) {
        return handled;
    }
    Animation* hitClip = NULL;
    s32 i = self->hitClipCount;
    while (--i >= 0) {
        AgentHitClip* choice = &self->hitClips[i];
        if (choice->attackMask & ev->attackMask) {
            hitClip = choice->clip;
            break;
        }
    }
    if (self->facesHits != 0 && Vu0::ToFloat(Vu0::Length(Vu0::Q(ev->velocity))) > 0.0001f) {
        self->facingLocked = 0;
        f32 heading = ArctangentOfRatio(-ev->velocity.y, -ev->velocity.x);
        f32 turn = WrapAngle(heading - self->heading);
        SetAgentFacingAngles(self, WrapAngle(self->heading + turn * self->hitTurnFraction), self->pitch);
        TurnCharacterTowardHeading(self);
    }
    ChangeAgentState(self, self->hitsLeft > 0 ? AGENT_STATE_HURT : AGENT_STATE_DEFEATED, hitClip);
    // The effects go off at the height of the hit, away from the attacker
    if (self->hitEffect) {
        msg.flags = SPAWN_MESSAGE_DIRECTION | SPAWN_MESSAGE_POINT;
        msg.point = self->worldPos;
        msg.point.z = ev->pos.z;
        if (ev->source && (ev->source->desc->flags & CLASS_FLAG_PLACED_OBJECT) != 0) {
            Vu0::Q(msg.direction) =
                Vu0::DivX(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(ev->source->worldPos)),
                          Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(ev->source->worldPos))));
        } else {
            Vu0::Set(msg.direction, Vu0::NormalizeOr(Vu0::Q(ev->velocity), Vu0::Q(g_unitXVector)));
        }
        self->hitEffect->desc->receiveMessage(self->hitEffect, &msg);
    }
    ((HitNotice*)&msg)->receiver = self;
    ((HitNotice*)&msg)->source = ev->source;
    self->desc->sendNotification(self, OBJECT_NOTIFY_HIT, &msg);
    return handled;
}

// Turns a hit request into the event an attack makes: a hit that makes it sink counts as a jump attack, the
// hit of an explosive as a projectile's, and any other as the cane's.
s32 ApplyHitToAgent(Agent* self, HitRequest* request)
{
    ObjectEvent event;

    if (self->descriptor()->isImmuneToHit(self, request->kind) != 0) {
        return 0;
    }
    FillMemory(&event, 0, sizeof(event));
    event.source = request->source;
    event.target = self;
    if (request->kind == HIT_KIND_SINK) {
        // The two enums share this value: HIT_KIND_SINK is ATTACK_KIND_JUMP_ATTACK.
        event.attackMask = request->kind;
    } else if (!event.source) {
        event.attackMask = ATTACK_KIND_CANE;
    } else if (event.source->desc->flags & CLASS_FLAG_EXPLOSIVE) {
        event.attackMask = ATTACK_KIND_PROJECTILE;
    } else {
        event.attackMask = ATTACK_KIND_CANE;
    }
    event.pos = self->worldPos;
    return DeliverObjectEvent(&event, 0, NULL) != NULL;
}

s32 IsAgentImmuneToHit(Agent* self, s32 kind)
{
    return self->immuneToHits != 0;
}

// Acts on what the notifications of the last frame asked for. A defeated agent keeps the last frame of its
// clip.
void ApplyPendingAgentChanges(Agent* self)
{
    if (self->requestBits == 0) {
        return;
    }
    if (self->requestBits & AGENT_REQUEST_END_STATE_CLIP) {
        if (self->statePlayer) {
            if (self->state != AGENT_STATE_DEFEATED) {
                StopAnimationPlayer(self->statePlayer);
                self->statePlayer = NULL;
            } else {
                self->statePlayer->time = self->statePlayer->anim->length;
                self->statePlayer->delay = F32_MAX;
            }
        }
        self->requestBits &= ~AGENT_REQUEST_END_STATE_CLIP;
    }
    if (self->requestBits & AGENT_REQUEST_CHANGE_STATE) {
        ChangeAgentState(self, self->requestedState, NULL);
    }
}

// Leaps to the next point of the path. A leap shorter or longer than the clip's own takes less or more time
// in proportion, within leapFractionRange.
void LeapAgentToPathPoint(Agent* self)
{
    s32 last = self->pathCount - 1;
    s32 index = self->pathIndex;
    index = (index < last) ? index : last;
    Vec4 target;
    target = self->pathPoints[index];
    Vec4 toTarget;
    Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(target), Vu0::Q(self->worldPos));
    f32 dist = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(toTarget), Vu0::Q(toTarget))));
    f32 fraction = ClampToRange(&self->leapFractionRange, dist / fabsf(self->leapSpan));
    f32 time = fraction * self->leapDuration;
    // The launch velocity that lands there under gravity: distance / time - gravity * time / 2
    Vec4 vel;
    Vu0::Q(vel) = Vu0::MulXSum(Vu0::Q(toTarget), Vu0::Scalar(1.0f / time), Vu0::Q(self->gravity), Vu0::Scalar(time * -0.5f));
    self->descriptor()->setVelocity(self, &vel);
    self->leapLandTime = g_gameClock.time + time;
    f32 speed = Vu0::ToFpuFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(toTarget), Vu0::Q(toTarget))));
    self->leapEndPoint = target;
    u128 endVelocity = Vu0::MulAddX(Vu0::Q(vel), Vu0::Q(self->gravity), Vu0::Scalar(time));
    Vu0::Q(self->leapEndVelocity) = endVelocity;
    if (speed > 1.0f) {
        f32 heading = ArctangentOfRatio(toTarget.y, toTarget.x);
        if (self->leapSpan < 0.0f) {
            heading += PI;
        }
        SetAgentFacingAngles(self, heading, 0.0f);
        Vec4 reverseVector;
        u128 reverse = Vu0::FromFloat(-1.0f);
        u128 localVel = Vu0::RotateTransposed(self->headingMatrix, Vu0::MulX(Vu0::Q(vel), reverse));
        Vu0::Q(reverseVector) = reverse;
        Vu0::Q(self->headingVelocity) = localVel;
    } else {
        self->headingVelocity = g_zeroVector;
    }
}

// Ends the leap: the clip stops looping in the air and goes on to its landing.
void LandAgentLeap(Agent* self)
{
    self->loopsUntilLanding = 0;
    self->pathValid = 0;
    f32 landingTime = GetAnimationMarkerTime(self->statePlayer->anim, ANIMATION_MARKER_LANDING);
    SeekAnimationPlayer(self->statePlayer, ANIM_SEEK_ABSOLUTE, landingTime, 1.0f);
    self->leapLandTime = 0.0f;
}

// Whether the agent taunts after a hit on receiver: receiver is its target, and it either takes part in the
// attack or dealt the hit itself, with a part of its body or a projectile.
s32 ShouldAgentTauntAfterHit(Agent* self, Collider* receiver, Collider* source)
{
    if (receiver != self->target) {
        return 0;
    }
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
    if (source && (source->root == self->root || (self->projectilePool && IsObjectInPool(self->projectilePool, source)))) {
        return 1;
    }
    return 0;
}

void HandleAgentNotification(Agent* self, s32 kind, ObjectNotice* notice)
{
    HandleControllableNotification(self, kind, notice);
    switch (kind) {
    case OBJECT_NOTIFY_ANIMATION_ENDED:
        if ((void*)notice == self->statePlayer) {
            self->requestBits |= AGENT_REQUEST_END_STATE_CLIP;
        } else if ((void*)notice == self->patrolPlayer) {
            SetAgentPatrolClip(self, NULL);
        }
        break;
    // The patrol has reached a stop. If the stop is one of a group, the guard waits there until the others
    // of its squad have reached theirs (UpdatePatrolStopGroup)
    case OBJECT_NOTIFY_ANIMATION_OBJECT: {
        if (notice->player != self->patrolPlayer) {
            break;
        }
        PatrolStop* reachedStop = (PatrolStop*)notice->reached;
        self->patrolStop = reachedStop;
        reachedStop->desc->addListener(reachedStop, self);
        self->requestBits |= AGENT_REQUEST_CHANGE_STATE;
        self->requestedState = AGENT_STATE_PATROL_ACTION;
        s32 state;
        s32 groupId = self->patrolStop->groupId;
        GuardSquad* squad;
        if (groupId != OBJECT_ID_NONE && (squad = self->squad)) {
            if (squad->waitingStopGroupId == OBJECT_ID_NONE) {
                squad->waitingStopGroupId = groupId;
            }
            state = self->squad->waitingStopGroupId == self->patrolStop->groupId ? PATROL_STOP_READY : PATROL_STOP_ON;
        } else {
            state = PATROL_STOP_ON;
        }
        SetPatrolStopState(self->patrolStop, state);
        break;
    }
    // The stop's group is ready, or a stop without an animation has lasted its time
    case OBJECT_NOTIFY_STATE_CHANGED:
        if (notice->stop != self->patrolStop) {
            break;
        }
        switch (notice->state) {
        case PATROL_STOP_ON:
            if (self->state == AGENT_STATE_PATROL_ACTION) {
                PlayAgentPatrolStopAnimation(self);
            }
            break;
        case PATROL_STOP_OFF:
            self->requestedState = AGENT_STATE_PATROL;
            self->requestBits |= AGENT_REQUEST_CHANGE_STATE;
            break;
        }
        break;
    case OBJECT_NOTIFY_ANIMATION_MARKER: {
        AnimationPlayer* player = notice->player;
        Animation* anim = player->anim;
        if (player != self->statePlayer) {
            break;
        }
        switch (notice->code) {
        // The agent takes the velocity of the clip's own motion
        case ANIMATION_MARKER_ROOT_MOTION:
            if (!anim->rootMotionTrack) {
                break;
            }
        rootMotion: {
            Vec4 trackVel;
            Vec4 reverseVector;
            PositionCurve* curve = anim->rootMotionTrack->pos;
            curve->vt->evaluate(curve, self, notice->time, player->speed, 0, NULL, &trackVel);
            u128 reverse = Vu0::FromFloat(-1.0f);
            Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(trackVel), reverse);
            Vu0::Q(trackVel) = Vu0::Rotate(self->headingMatrix, Vu0::Q(trackVel));
            Vu0::Q(reverseVector) = reverse;
            self->descriptor()->setVelocity(self, &trackVel);
            break;
        }
        // It then keeps to it, up to the OFF marker
        case ANIMATION_MARKER_FOLLOW_MOTION_ON:
            if (!FindAnimationMarkerEvent(anim, ANIMATION_MARKER_FOLLOW_MOTION_OFF)) {
                break;
            }
            if (!anim->rootMotionTrack || !anim->rootMotionTrack->pos) {
                break;
            }
            self->followsClipMotion = 1;
            goto rootMotion;
        case ANIMATION_MARKER_FOLLOW_MOTION_OFF:
            self->followsClipMotion = 0;
            break;
        // The clip's own leap, from its take-off to where its loop in the air begins or, without a loop,
        // to its landing
        case ANIMATION_MARKER_LEAP_BEGIN: {
            self->leapActive = 1;
            self->pathValid = 0;
            AnimEvent* takeOff = FindAnimationMarkerEvent(anim, ANIMATION_MARKER_TAKE_OFF);
            AnimEvent* loopBack = FindAnimationMarkerEvent(anim, ANIMATION_MARKER_ARM_LOOP_BACK);
            AnimEvent* landing = FindAnimationMarkerEvent(anim, ANIMATION_MARKER_LANDING);
            AnimEvent* airborneLoop = FindAnimationMarkerEvent(anim, ANIMATION_MARKER_AIRBORNE_LOOP);
            if (!takeOff || !landing || !loopBack) {
                break;
            }
            AnimEvent* end = airborneLoop ? airborneLoop : landing;
            Vec4 leapStart;
            Vec4 leapEnd;
            anim->rootMotionTrack->pos->vt->evaluate(anim->rootMotionTrack->pos, self, takeOff->time.f, 0.0f,
                                                     0, &leapStart, NULL);
            anim->rootMotionTrack->pos->vt->evaluate(anim->rootMotionTrack->pos, self, end->time.f, 0.0f, 0, &leapEnd, NULL);
            self->leapSpan = leapEnd.x - leapStart.x;
            self->leapDuration = (end->time.f - takeOff->time.f) / anim->speedScale;
            break;
        }
        case ANIMATION_MARKER_LEAP_END:
            self->leapActive = 0;
            break;
        case ANIMATION_MARKER_TAKE_OFF:
            self->descriptor()->leapToPathPoint(self);
            break;
        // From here the clip loops in the air until the agent lands: the landing marker goes back to the
        // start of the loop, or holds the clip where there is none
        case ANIMATION_MARKER_ARM_LOOP_BACK:
            self->loopsUntilLanding = 1;
            break;
        case ANIMATION_MARKER_LANDING:
            if (self->loopsUntilLanding != 0) {
                AnimEvent* loopStart = FindAnimationMarkerEvent(anim, ANIMATION_MARKER_AIRBORNE_LOOP);
                f32 seekTime = loopStart ? loopStart->time.f : notice->time;
                SeekAnimationPlayer(self->statePlayer, ANIM_SEEK_ABSOLUTE, seekTime, loopStart ? 1.0f : 0.0f);
            }
            break;
        case ANIMATION_MARKER_STATE_LOCK_ON:
            self->stateLocked = 1;
            break;
        case ANIMATION_MARKER_STATE_LOCK_OFF:
            self->stateLocked = 0;
            break;
        case ANIMATION_MARKER_FACING_LOCK_ON:
            self->facingLocked = 1;
            break;
        case ANIMATION_MARKER_FACING_LOCK_OFF:
            self->facingLocked = 0;
            break;
        case ANIMATION_MARKER_HIT_IMMUNE_ON:
            self->immuneToHits = 1;
            break;
        case ANIMATION_MARKER_HIT_IMMUNE_OFF:
            self->immuneToHits = 0;
            break;
        case ANIMATION_MARKER_FIRE_PROJECTILE: {
            ObjectPool* pool = self->projectilePool;
            if (pool) {
                if (pool->targetId == OBJECT_ID_NONE) {
                    pool->target.frameObject = self->descriptor()->selectTarget(self);
                }
                LaunchChosenPoolObject(self->projectilePool, 1);
            }
            break;
        }
        }
        break;
    }
    case OBJECT_NOTIFY_CONTACT_BEGAN:
        if (notice->object == self && self->loopsUntilLanding != 0) {
            self->descriptor()->landLeap(self);
        }
        break;
    // The guards taunt a target that was hit, the nearest first and the others after it over the rest of
    // tauntDelayRange
    case OBJECT_NOTIFY_HIT: {
        HitNotice* hit = (HitNotice*)notice;
        Collider* receiver = (hit->receiver->desc->flags & CLASS_FLAG_COLLIDER) ? hit->receiver : NULL;
        Collider* source = (hit->source->desc->flags & CLASS_FLAG_COLLIDER) ? (Collider*)hit->source : NULL;
        if (!ShouldAgentTauntAfterHit(self, receiver, source)) {
            break;
        }
        Collider* found[32];
        f32 dist = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(receiver->worldPos))));
        s32 count = 0;
        s32 nearer = 0;
        s32 n = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_AGENT, NULL, ARRAY_COUNT(found), found);
        for (s32 i = 0; i < n; i++) {
            Agent* mate = (Agent*)found[i];
            if (mate == self) {
                continue;
            }
            if (!ShouldAgentTauntAfterHit(mate, receiver, source)) {
                continue;
            }
            count++;
            nearer += Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(mate->worldPos), Vu0::Q(receiver->worldPos)))) < dist;
        }
        if (nearer == 0) {
            self->tauntTime = g_gameClock.time + self->tauntDelayRange.lo;
        } else {
            f32 share = RandomFloatInRange((f32)(nearer - 1) / (f32)count, (f32)nearer / (f32)count);
            self->tauntTime = g_gameClock.time + (1.0f - share) * self->tauntDelayRange.lo + share * self->tauntDelayRange.hi;
        }
        break;
    }
    }
}

// A plain agent does not search.
s32 AnswerAgentSearchPoll(Agent* self)
{
    return AGENT_SEARCH_OVER_NOW;
}

// Whether the agent may attack its target now: the target is not reeling from another hit, it is in range
// and in front, the cooldown is over and, for an agent that throws, there is something to throw. The
// nearer the target, the less squarely the agent has to face it.
s32 CanAgentAttackTarget(Agent* self)
{
    Controllable* target = (Controllable*)self->descriptor()->selectTarget(self);
    if (!target) {
        return 0;
    }
    if ((target->desc->flags & CLASS_FLAG_CONTROLLABLE) != 0) {
        if (target->descriptor()->getHitPhase(target) != HIT_PHASE_NONE) {
            return 0;
        }
    }
    f32 dist = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(target->worldPos))));
    if (!IsInsideRange(&self->attackRange, dist)) {
        return 0;
    }
    f32 bearing = fabsf(ComputeAgentTargetBearing(self));
    f32 bearingScale = g_agentAttackBearingCurve.Eval(dist);
    bearingScale = ClampBetween(bearingScale, g_unitRange.lo, g_unitRange.hi);
    if (self->attackAngleLimit < bearingScale * bearing) {
        return 0;
    }
    if (g_gameClock.time < self->nextAttackTime) {
        return 0;
    }
    if (self->projectilePool && !EnsureObjectPoolChoice(self->projectilePool)) {
        return 0;
    }
    return 1;
}

void DrawAgent(Agent* self, Camera* camera, FadedTransform* transform)
{
    DrawCharacter(self, camera, transform);
}

s32 IsAgentStateIndex(s32 index)
{
    return (u32)index < AGENT_STATE_COUNT;
}

// Sets the clip of a state by its id; ResolveAgentClips finds the clip.
void SetAgentStateClipId(Agent* self, s32 state, s32 id)
{
    if (IsAgentStateIndex(state)) {
        self->stateClips[state].id = id;
    }
}

void SetAgentStateClip(Agent* self, s32 state, s32 id)
{
    if (IsAgentStateIndex(state)) {
        IdObjectSlot* slot = &self->stateClips[state];
        slot->id = id;
        if (id == OBJECT_ID_NONE) {
            slot->obj = NULL;
        } else {
            slot->obj = ResolveAgentClip(self, id);
        }
    }
}

BaseObject* GetAgentStateClip(Agent* self, s32 state)
{
    if (!IsAgentStateIndex(state)) {
        return NULL;
    }
    return self->stateClips[state].obj;
}

// Adds a clip for the hits of the attacks in attackMask, in place of the clip of HURT or DEFEATED.
void AddAgentHitClip(Agent* self, s32 attackMask, s32 id)
{
    s32 n = self->hitClipCount;
    if ((u32)n < AGENT_HIT_CLIP_CAPACITY) {
        self->hitClipCount = n + 1;
        AgentHitClip* hitClip = &self->hitClips[n];
        hitClip->attackMask = attackMask;
        hitClip->id = id;
    }
}

// Finds a clip by its id and makes it ready to be played on the agent.
Animation* ResolveAgentClip(Agent* self, s32 id)
{
    Animation* clip = (Animation*)FindFirstObjectById(self->world,
                                                      OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS, id,
                                                      self->copySource);
    if (clip) {
        clip->autoStart = 0;
        MakeObjectRootMotionTrack(clip, self);
        StartAndDetachObject(clip);
    }
    return clip;
}

// Finds the clips whose ids were set since the last call.
void ResolveAgentClips(Agent* self)
{
    IdObjectSlot* slot = self->stateClips;
    for (s32 left = AGENT_STATE_COUNT - 1; left >= 0; left--, slot++) {
        if (slot->id != OBJECT_ID_NONE) {
            slot->obj = ResolveAgentClip(self, slot->id);
            slot->id = OBJECT_ID_NONE;
        }
    }

    for (s32 i = 0; i < self->hitClipCount; i++) {
        AgentHitClip* hitClip = &self->hitClips[i];
        if (hitClip->id != OBJECT_ID_NONE) {
            hitClip->clip = ResolveAgentClip(self, hitClip->id);
            hitClip->id = OBJECT_ID_NONE;
        }
    }
}

void SetAgentHitEffectId(Agent* self, s32 id)
{
    self->hitEffectId = id;
    self->hasHitEffectId = 1;
}

void SetAgentProjectilePoolId(Agent* self, s32 id)
{
    self->projectilePoolId = id;
    self->hasProjectilePoolId = 1;
}

void SetAgentStateShapeId(Agent* self, s32 state, s32 id)
{
    if (IsAgentStateIndex(state)) {
        self->stateShapes[state].id = id;
    }
}

void ResolveAgentStateShapes(Agent* self)
{
    for (s32 i = 0; i < AGENT_STATE_COUNT; i++) {
        IdObjectSlot* slot = &self->stateShapes[i];
        if (slot->id != OBJECT_ID_NONE) {
            BaseObject* shape = FindFirstObjectById(self->world,
                                                    OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS,
                                                    slot->id, self);
            slot->obj = shape;
            if (shape) {
                StartAndDetachObject(shape);
            }
        }
    }
}

// Adds a part of the agent that hits its target with a HitKind while an attack has it out.
void AddAgentAttackPart(Agent* self, s32 id, s32 hitKind)
{
    u32 n = self->attackPartCount;
    if (n < AGENT_ATTACK_PART_CAPACITY) {
        self->attackPartCount = n + 1;
        AgentAttackPart* part = &self->attackParts[n];
        part->id = id;
        part->hitKind = hitKind;
    }
}

void SetAgentPathGraphId(Agent* self, s32 id)
{
    PointGraphObject* graph;
    if (id == OBJECT_ID_NONE) {
        graph = NULL;
    } else {
        graph = (PointGraphObject*)FindNearestObjectById(self->world, id, self);
        if (!graph) {
            return;
        }
    }
    if (graph != self->pathGraph) {
        self->pathValid = 0;
    }
    self->pathGraphId = id;
    self->pathGraph = graph;
}

// Picks the agent's target and listens to it: the player's decoy, its assigned target, or the active
// controllable. The active controllable is no target while it goes down from a hit.
PlacedObject* SelectAgentTarget(Agent* self)
{
    PlacedObject* chosen;
    if (self->decoyTarget) {
        chosen = (PlacedObject*)self->decoyTarget;
    } else if (self->hasAssignedTarget != 0) {
        chosen = self->assignedTarget;
    } else {
        chosen = GetActiveControllable();
    }
    Controllable* active = GetActiveControllable();
    if (active && active == chosen && active->descriptor()->getHitPhase(active) == HIT_PHASE_DOWN) {
        chosen = NULL;
    }
    BaseObject* current = self->target;
    if (chosen == current) {
        return chosen;
    }
    if (current) {
        current->desc->removeListener(current, self);
    }
    if (chosen) {
        chosen->desc->addListener(chosen, self);
    }
    self->target = chosen;
    return chosen;
}

void StoreAgentTarget(Agent* self, PlacedObject** out)
{
    *out = self->descriptor()->selectTarget(self);
}

void AssignAgentTarget(Agent* self, PlacedObject* target)
{
    self->assignedTarget = target;
    self->hasAssignedTarget = 1;
}

// Assigns the agent the nearest of the objects with the id of its assigned target, going by where they and
// the agent will be in g_agentLeadTime. The present one is kept unless another is clearly nearer.
void PickAgentAssignedTarget(Agent* self)
{
    PlacedObject* found[32];
    Vec4 vel;
    Vec4 here;
    Vec4 there;
    Vec4 leadSplat;
    s32 n = GatherObjectsWithId(self->world, OBJECT_SEARCH_WORLD, self->assignedTargetId, NULL, ARRAY_COUNT(found), found);
    PlacedObject* pick = NULL;
    f32 bestDistSq = F32_MAX;
    vel = self->velocity;
    vel.z = 0.0f;
    Vu0::Vec leadTime;
    leadTime.q = Vu0::LoadX(g_agentLeadTime);
    Vu0::Q(leadSplat) = leadTime.q;
    Vu0::Q(here) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(vel), Vu0::Q(leadSplat));
    for (s32 i = 0; i < n; i++) {
        PlacedObject* candidate = found[i];
        vel = candidate->velocity;
        vel.z = 0.0f;
        Vu0::Q(there) = Vu0::MulAddX(Vu0::Q(candidate->pos), Vu0::Q(vel), leadTime.q);
        Vu0::V(leadSplat) = leadTime;
        u128 delta = Vu0::Sub(Vu0::Q(here), Vu0::Q(there));
        f32 distSq = Vu0::ToFloat(Vu0::Dot(delta, delta));
        if (candidate == self->assignedTarget) {
            distSq *= 0.5f;
        }
        if (distSq < bestDistSq) {
            bestDistSq = distSq;
            pick = candidate;
        }
    }
    self->assignedTarget = pick;
    self->hasAssignedTarget = 1;
}

void SetAgentDecoyTarget(Agent* self, BaseObject* decoy)
{
    self->decoyTarget = decoy;
}

// An agent on its feet is held by the ground alone and slides along everything else; one that is down drags
// on all it touches.
void ComputeAgentContactMaterial(Agent* self, BodyContact* out, s32 side)
{
    if (self->contactsDisabled != 0) {
        f32 friction = g_agentDisabledContactFriction;
        f32 bounce = g_agentDisabledContactBounce;
        out->friction = friction;
        out->bounce = bounce;
    } else if (self->descriptor()->isGroundContact(self, out, side) != 0) {
        f32 friction = self->groundFriction;
        out->bounce = 0.0f;
        out->friction = friction;
    } else {
        out->friction = 0.0f;
        out->bounce = 0.0f;
    }
}

// Sets the limit on the friction of level ground to 0 while the agent is down.
void ClampAgentContactLimit(Agent* self, s32 flags, ActiveSetItem* item)
{
    ClampCharacterContactLimit(self, flags, item);
    if (self->contactsDisabled != 0) {
        if ((flags & (SOLVE_VELOCITY | SOLVE_ITEM_FRICTION)) == (SOLVE_VELOCITY | SOLVE_ITEM_FRICTION)) {
            if (item->contact->normal.z > FLOOR_MIN_NORMAL_Z) {
                item->limit = 0.0f;
            }
        }
    }
}

void SetAgentAttackAngleDegrees(Agent* self, f32 degrees)
{
    self->attackAngleLimit = degrees * RADIANS_PER_DEGREE;
}

// Adds an alarm that alerts the agent's squad.
void AddAgentAlarm(Agent* self, Alarm* alarm)
{
    AddGuardSquadAlarm(self->squad, alarm);
}

// Adds four clips made to be played in turn: one starts as far through as the last was left.
void AddAgentClipGroup(Agent* self, s32 id0, s32 id1, s32 id2, s32 id3)
{
    if ((u32)self->clipGroupCount < AGENT_CLIP_GROUP_CAPACITY) {
        AgentClipGroup* group = &self->clipGroups[self->clipGroupCount];
        self->clipGroupCount++;
        group->ids[0] = id0;
        group->ids[1] = id1;
        group->ids[2] = id2;
        group->ids[3] = id3;
    }
}

// Adds the contact the agent stands on, and collects what its attack parts touch of its target or a decoy
// for DeliverAgentAttackHits.
void CollideAgentWithObject(Agent* self, Collider* other, s32 faceCount, FaceTreeNode* faces,
                            FaceTreeNode* tree, BodyContact** contacts)
{
    if (self->contactsDisabled == 0) {
        AddCharacterProbeContact(self, other, tree, contacts);
    }
    if (other != self->descriptor()->selectTarget(self)) {
        if (other->parent) {
            return;
        }
        if (!IsObjectOfKind(other, CLASS_DECOY)) {
            return;
        }
    }
    for (s32 i = 0; i < self->attackPartCount; i++) {
        AgentAttackPart* attackPart = &self->attackParts[i];
        if (IsObjectAttached(attackPart->part)) {
            if (other->colliderFlags & COLLIDER_FLAG_SPHERE) {
                Collider* part = attackPart->part;
                AddSphereMeshContacts(other, other->sphereRadius, &other->worldPos, part, part->tree.count, part->tree.nodes,
                                NULL, &self->attackContacts);
            } else if (faces) {
                AddMeshMeshContacts(attackPart->part, other, faceCount, faces, tree, &self->attackContacts);
            }
        }
    }
}

// HitRequest::onHit of an attack that throws its target.
void LaunchObjectHitByAgent(Agent* self, PlacedObject* other)
{
    other->descriptor()->setVelocity(other, &self->launchVelocity);
    if (IsObjectOfKind(other, CLASS_PLAYER)) {
        SetPlayerState((Player*)other, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
    }
}

// The event of an agent's attack on something that takes no hit requests.
inline void InitAgentContactEvent(ObjectEvent* ev, Agent* self, Collider* part)
{
    FillMemory(ev, 0, sizeof(*ev));
    ev->pos = self->worldPos;
    ev->target = part;
    ev->source = self;
}

// For how many seconds from the start of an attack on an agent the player is safe from it.
#define AGENT_PLAYER_ATTACK_GRACE 0.25f

// Stores and returns the velocity, at the touching point, of the part on one end of a contact.
static inline Vec4* PartVelocityAtContact(BodyContact* contact, s32 side, Vec4* velocity)
{
    ComputeObjectMotionInFrame(contact->end[side].part, NULL, &contact->end[1 - side].point, velocity, NULL, NULL, NULL);
    return velocity;
}

// The player wins an exchange of blows: an attack of his on the agent keeps him safe for
// AGENT_PLAYER_ATTACK_GRACE.
static inline void HitAttackContacts(Agent* self, PlacedObject* target)
{
    if (self->contactsDisabled != 0 || !self->attackContacts) {
        return;
    }
    BodyContact* head = self->attackContacts;
    Player* player = g_player;
    if ((target == player || target == self->decoyTarget) && self->ignoresAttackGrace == 0) {
        AimSpot* aimed = player->aimTarget;
        if (aimed) {
            PlacedObject* aimedPart = aimed->parent;
            if (aimedPart && aimedPart->root == self) {
                switch (player->caneMode) {
                case PLAYER_CANE_MODE_FOREHAND:
                case PLAYER_CANE_MODE_BACKHAND:
                case PLAYER_CANE_MODE_FOREHAND_STANDING:
                case PLAYER_CANE_MODE_BACKHAND_STANDING:
                    if (g_gameClock.time - player->caneModeStartTime < AGENT_PLAYER_ATTACK_GRACE) {
                        return;
                    }
                }
                if (g_player->state == PLAYER_STATE_DIVE
                    && g_gameClock.time - g_player->stateStartTime < AGENT_PLAYER_ATTACK_GRACE) {
                    return;
                }
                switch (g_player->subState) {
                case PLAYER_SUBSTATE_JUMP_ATTACK:
                case PLAYER_SUBSTATE_DIVE_COLLECTION:
                    if (g_gameClock.time - g_player->subStateStartTime < AGENT_PLAYER_ATTACK_GRACE) {
                        return;
                    }
                }
            }
        }
    }
    for (BodyContact* contact = head; contact; contact = contact->next) {
        s32 side = GetContactEndOf(contact, self);
        s32 i;
        AgentAttackPart* attackPart;
        for (i = 0; i < self->attackPartCount; i++) {
            attackPart = &self->attackParts[i];
            if (attackPart->part == contact->end[side].part && IsObjectAttached(attackPart->part)) {
                break;
            }
        }
        if (i < self->attackPartCount) {
            Collider* part = contact->end[1 - side].part;
            HitRequest request;
            Vec4 vel;
            if (IsObjectOfKind(part, CLASS_CONTROLLABLE)) {
                InitHitRequest(&request, attackPart->hitKind, self);
                // The target is thrown the way the part moves, and up; a flying agent's knockdown
                // drops it on the spot
                switch (request.kind) {
                case HIT_KIND_KNOCKDOWN:
                    if (self->flies != 0) {
                        request.onHit = (HitReactionFn)LaunchObjectHitByAgent;
                        self->launchVelocity = g_zeroVector;
                        break;
                    }
                    // fall through
                case HIT_KIND_KNOCKBACK:
                    Vu0::Q(vel) = Vu0::MulX(Vu0::Vec::Of(*PartVelocityAtContact(contact, side, &vel)),
                                            Vu0::Vec::Scalar(g_agentHitVelocityBoost + 1.0f)).q;
                    ClampVectorLength(&vel, &vel, g_agentHitMaxSpeed);
                    vel.z = MaxF(g_agentHitMinUpSpeed, vel.z);
                    request.onHit = (HitReactionFn)LaunchObjectHitByAgent;
                    self->launchVelocity = vel;
                    break;
                }
                ((Controllable*)part)->descriptor()->applyHit((Controllable*)part, &request);
            } else {
                ObjectEvent ev;
                InitAgentContactEvent(&ev, self, part);
                PartVelocityAtContact(contact, side, &ev.velocity);
                ev.attackMask = ATTACK_KIND_CANE;
                DeliverObjectEvent(&ev, 0, NULL);
            }
            for (i = 0; i < self->attackPartCount; i++) {
                self->attackParts[i].part->desc->removeFromParent(self->attackParts[i].part);
            }
            break;
        }
    }
}

// Hits what the attack parts touched this frame, once: the parts then leave the world.
void DeliverAgentAttackHits(Agent* self)
{
    PlacedObject* target = self->descriptor()->selectTarget(self);
    if (!target) {
        return;
    }
    HitAttackContacts(self, target);
    FreePooledContactChain(self->world, self->attackContacts);
    self->attackContacts = NULL;
}

// Sends the agent on another patrol, or on none; a calm guard sets off for it at once.
void SetAgentPatrolClip(Agent* self, Animation* clip)
{
    if (clip == self->patrolClip) {
        return;
    }
    AnimationPlayer* player = self->patrolPlayer;
    if (player) {
        StopAnimationPlayer(player);
        self->patrolPlayer = NULL;
    }
    self->patrolClip = clip;
    if (GetAgentSquadState(self) == GUARD_SQUAD_STATE_CALM) {
        self->requestedState = AGENT_STATE_DECIDE;
        self->requestBits |= AGENT_REQUEST_CHANGE_STATE;
    }
    Animation* newClip = self->patrolClip;
    if (newClip) {
        FindNearestAnimationPathTime(newClip, self, 0.0f, &self->worldPos, &self->patrolSavedTime, NULL, NULL);
    }
}

// What touches an agent is hurt.
s32 PrepareAgentHit(Agent* self, Collider* part, HitRequest* request)
{
    return 1;
}

// A plain agent sees nothing.
s32 CanAgentSeeTarget(Agent* self)
{
    return 0;
}

// Whether the agent's target is the player and he is hidden: invisible, in a barrel, or sneaking along a
// wall with his back to the agent.
s32 IsPlayerHiddenFromAgent(Agent* self)
{
    Player* player = (Player*)self->descriptor()->selectTarget(self);
    if (!IsObjectOfKind(player, CLASS_PLAYER)) {
        return 0;
    }
    if (player->state != PLAYER_STATE_CONTEXT) {
        return 0;
    }
    Vec4 toPlayerStored;
    u128 toPlayer = Vu0::Sub(Vu0::Q(player->worldPos), Vu0::Q(self->worldPos));
    u128 toPlayerCopy = Vu0::Copy(toPlayer);
    Vu0::Q(toPlayerStored) = toPlayerCopy;
    switch (player->contextMode) {
    case PLAYER_CONTEXT_MODE_INVISIBLE:
        if (GetUsableVaultRewards() & (VAULT_REWARD_INVISIBILITY | VAULT_REWARD_INVISIBLE_MOVE)) {
            return 1;
        }
        break;
    case PLAYER_CONTEXT_MODE_SNEAK:
        if (player->sneakCurve && player->sneakCurve->revealsPlayer != 0) {
            return 0;
        }
        if (player->sneakPoint && player->sneakPoint->revealsPlayer != 0) {
            return 0;
        }
        if (Vu0::ToFloat(Vu0::Dot(toPlayerCopy, Vu0::Q(player->worldRot.r[0]))) > 0.0f) {
            return 1;
        }
        break;
    case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
        if (player->sneakCurve && player->sneakCurve->revealsPlayer != 0) {
            return 0;
        }
        if (player->sneakPoint && player->sneakPoint->revealsPlayer != 0) {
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

s32 IsAgentFacingBlocked(Agent* self)
{
    return self->facingLocked != 0 || self->facingHeld != 0 || (g_player && g_player->stunActive != 0);
}
