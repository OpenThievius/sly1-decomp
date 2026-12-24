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
#include "agent.h"
#include "player.h"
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
#include "aim_spot.h"
#include "triggered_effect.h"
#include "effect_spawner.h"
#include "heading_direction.h"
#include "object_link.h"
#include "functions/agent.h"
#include "functions/guard_squad.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/curve_segment.h"
#include "functions/triggered_effect.h"
#include "functions/object_finder.h"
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
#include "functions/animation.h"
#include "functions/object_class.h"
#include "functions/arccosine.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "libm.h"
#include "scale_matrix.h"
#include "scaled_quadword.h"

// Agent::requestBits: what ApplyPendingAgentChanges does at the next update.
enum AgentRequestBit {
    AGENT_REQUEST_CHANGE_STATE = 1,     // change to requestedState
    AGENT_REQUEST_END_STATE_CLIP = 2,   // the state player ended: stop it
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
    self->ledgeClass = LEDGE_CLASS_NO_HANG;
    self->attackRange.Set(0.0f, 300.0f);
    self->attackCooldownRange.Set(0.2f, 0.5f);
    self->attackAngleLimit = DEGREES_TO_RADIANS(10.0f);
    s32 i;
    for (i = 0; i < AGENT_STATE_COUNT; i++) {
        self->stateClips[i].id = OBJECT_ID_NONE;
    }
    for (i = 0; i < AGENT_STATE_COUNT; i++) {
        self->stateShapes[i].id = OBJECT_ID_NONE;
    }
    self->defeatedFlagIndex = TakeFlagTableIndex(&g_flagTable);
    self->ledgeClass = LEDGE_CLASS_NO_HANG;
    self->usesStartPhase = 1;
    self->assignedTargetId = OBJECT_ID_NONE;
    self->chaseSpeedCurve.c[0] = 1.0f;
    self->coinDropCount = COIN_DROP_ASSISTED;
    SetControllableEnabled(self, 0);
    // Bug: stored without scaling the gravity, so an agent falls as the world does, or a third more weakly than
    // its level asks.
    self->gravityScale = 1.5f;
    self->startPhase = -1.0f;
    self->copySource = self;
    self->tauntTime = TIME_NEVER;
    self->loseTargetTime = TIME_NEVER;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE] = OBJECT_EVENT_FLAG_DAMAGE;
    self->leapFractionRange.Set(1.0f, 2.5f);
    self->tauntDelayRange.Set(0.0f, 0.8f);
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
    if (self->hasHitEffectId) {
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

// Finds the agent's parts, takes its first shape and enters its first state. A guard that was already defeated
// at the checkpoint the level restarts from leaves it at once.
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
        attackPart->part = (Collider*)FindFirstObjectById(self->world,
                                                          OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_UNATTACHED,
                                                          attackPart->id, self);
        if (attackPart->part) {
            attackPart->part->partUntouchable = 1;
            attackPart->part->desc->removeFromParent(attackPart->part);
        }
    }
    if (self->hasProjectilePoolId) {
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
    if (self->state == AGENT_STATE_DEFEATED && !other->treeLocked) {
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
    StopAndClearAnimationPlayer(&self->statePlayer);
    StopAndClearAnimationPlayer(&self->patrolPlayer);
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

#define AGENT_LEAP_MAX_FORCE 20000.0f

// Drives the agent for one step of the physics: along its clip's own motion, in flight, on a leap, turning
// back to its heading while hurt, or on foot.
void StepAgent(Agent* self, f32 dt)
{
    if (self->followsClipMotion) {
        Vec4 motion;
        Vec4 force;
        AnimationPlayer* player = self->statePlayer;
        PositionCurve* curve = player->anim->rootMotionTrack->pos;
        curve->vt->evaluate(curve, self, player->time, player->speed, 0, NULL, &motion);
        Vu0::Q(force) = Vu0::DivX(Vu0::Add(Vu0::Q(motion), Vu0::Q(self->headingVelocity)), Vu0::Scalar(dt));
        Vu0::Q(force) = Vu0::RotateVecRows(self->headingMatrix, Vu0::Q(force));
        AddColliderForce(self, &force);
        TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnRamp);
    } else if (self->flies) {
        // It flies more slowly the more it has to turn, and while it chases its speed also follows
        // chaseSpeedCurve by the distance to its goal
        Vec4 steerVelocity;
        f32 turnAngle = fabsf(Arccosine(Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->rot.r[0]), Vu0::Q(self->headingMatrix.r[0])))));
        f32 speedScale = g_unitRange.Limit(g_agentFlightTurnCurve.Eval(turnAngle));
        if (self->state == AGENT_STATE_CHASE) {
            f32 goalDistance = Vu0::Distance(self->snappedGoal, self->worldPos);
            speedScale *= g_unitRange.Limit(self->chaseSpeedCurve.Eval(goalDistance));
        }
        // headingVelocity points backward
        Mat3 backward = ScaleMatrix3x3(self->worldRot, Vu0::Scalar(-speedScale));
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
        ClampVectorLength(&force, &force, AGENT_LEAP_MAX_FORCE);
        AddColliderForce(self, &force);
        TurnColliderTowardRotation(self, dt, &self->headingMatrix, &self->turnRamp);
    } else if (self->state == AGENT_STATE_HURT && self->hurtSteers) {
        // It turns back toward its heading, the harder the further the clip has played
        Vec4 spinGains;
        Vec4 turnGains;
        f32 clipProgress = self->statePlayer ? self->statePlayer->time / self->statePlayer->anim->length : 1.0f;
        f32 strength = g_unitRange.Limit(g_agentHurtSteerCurve.Eval(clipProgress));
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
    return WrapAngle(ArctangentOfRatio(offset.y, offset.x) - GetRotationHeading(self->worldRot));
}

// Turns the agent toward the heading, and toward the pitch if it flies.
void SetAgentFacingAngles(Agent* self, f32 heading, f32 pitch)
{
    if (IsAgentFacingBlocked(self)) {
        return;
    }
    self->heading = heading;
    self->pitch = pitch;
    if (self->flies) {
        BuildYawPitchMatrix(heading, pitch, &self->headingMatrix);
    } else {
        BuildAxisAngleMatrix(&g_unitZVector, heading, &self->headingMatrix);
    }
}

// Changes state until the agent is content with the one it is in.
void SettleAgentState(Agent* self)
{
    if (self->stateLocked || self->stateForced || (g_player && g_player->stunActive)) {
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

// Works out the heading, the speed and, for a flying agent, the pitch to walk after the point its patrol clip moves.
static inline void ComputePatrolSteering(Agent* self, f32* heading, f32* pitch, f32* speed)
{
    ComputeFollowSteering(g_gameClock.dt, self->heading, self, NULL, NULL, heading, self->flies ? pitch : NULL, speed);
}

// Walks after the point its patrol clip moves along. The clip is played at the speed that suits the walk, so
// that the point waits for an agent that falls behind.
void SteerAgentAlongPatrolClip(Agent* self)
{
    f32 heading;
    f32 pitch = 0.0f;
    f32 speed;

    ComputePatrolSteering(self, &heading, &pitch, &speed);
    f32 walkSpeed = Vu0::ToFloat(Vu0::Length(Vu0::Q(self->headingVelocity)));
    if (speed > 0.0001f && walkSpeed > 0.0001f) {
        self->patrolPlayer->speed *= walkSpeed / speed;
    }
    SetAgentFacingAngles(self, heading, pitch);
}

// Has an agent whose squad is not alerted go for the player's decoy once it sees it. It gives the decoy up when that is
// gone or the squad is not alerted.
static inline void UpdateAgentDecoyTarget(Agent* self)
{
    if (!self->decoyTarget) {
        if (self->squad->state != GUARD_SQUAD_STATE_ALERTED) {
            PlacedObject* target = self->descriptor()->selectTarget(self);
            if (target && target == g_player && g_player->decoy && IsObjectAttached(g_player->decoy)) {
                SetAgentDecoyTarget(self, g_player->decoy);
                if (!self->descriptor()->canSeeTarget(self)) {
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
    } else if (!IsObjectAttached(self->decoyTarget) || self->squad->state != GUARD_SQUAD_STATE_ALERTED) {
        SetAgentDecoyTarget(self, NULL);
    }
}

// Sets the heading velocity to the clip's own motion, reversed, or to 0 without one.
static inline void SetHeadingVelocityFromClip(Agent* self)
{
    AnimationPlayer* player = self->statePlayer;
    if (player && player->anim->rootMotionTrack && player->anim->rootMotionTrack->pos) {
        PositionCurve* curve = player->anim->rootMotionTrack->pos;
        curve->vt->evaluate(curve, self, player->time, player->speed, 0, NULL, &self->headingVelocity);
        Vu0::Q(self->headingVelocity) = Vu0::Negate(Vu0::Q(self->headingVelocity));
    } else {
        self->headingVelocity = g_zeroVector;
    }
}

// The upward normal of the floor the agent stands on, straight up without one.
static inline void GetAgentFloorNormal(Agent* self, Vec4* up)
{
    s32 floorSide;
    BodyContact* floor = FindColliderFloorContact(self, 0, &floorSide);
    if (floor) {
        Vu0::V(*up) = Vu0::MulX(Vu0::Vec::Of(floor->normal), Vu0::Vec::LoadScalar(g_contactSideSigns[floorSide]));
    } else {
        *up = g_unitZVector;
    }
}

void UpdateAgent(Agent* self, f32 dt)
{
    UpdateCharacter(self, dt);
    if (self->repicksAssignedTarget) {
        PickAgentAssignedTarget(self);
    }
    UpdateAgentDecoyTarget(self);
    if (self->loopsUntilLanding && FindColliderFloorContact(self, 0, NULL)) {
        self->descriptor()->landLeap(self);
    }
    ApplyPendingAgentChanges(self);
    SettleAgentState(self);
    SetHeadingVelocityFromClip(self);
    self->descriptor()->updateGoal(self, 0);
    self->descriptor()->updateState(self);
    if (self->squad) {
        QueueGuardSquadUpdate(self->squad);
    }
    DeliverAgentAttackHits(self);
    // Tilt with the floor
    if (self->alignsToFloor) {
        Vec4 up;
        Mat3 headingTurn;
        Mat3 floorTilt;
        GetAgentFloorNormal(self, &up);
        BuildAxisAngleMatrix(&g_unitZVector, self->heading, &headingTurn);
        BuildShortestArcRotation(&g_unitZVector, &up, &floorTilt);
        self->headingMatrix = MulRotation(floorTilt, headingTurn);
    }
    ResetRootRestFrames(self);
    self->usesStartPhase = 0;
}

// The state the agent should be in, from the one it is in and its squad's: with a calm squad it goes back to
// its patrol, with a searching one to its search spot, and with an alerted one it notices the target and
// chases it. In most states it reacts to a change of its squad only after a delay of its own.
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
            case GUARD_SQUAD_STATE_CALM:
                next = AGENT_STATE_RETURN;
                break;
            case GUARD_SQUAD_STATE_SEARCHING:
                next = AGENT_STATE_GO_TO_SEARCH;
                break;
            case GUARD_SQUAD_STATE_ALERTED:
                next = AGENT_STATE_NOTICE;
                break;
            }
            break;
        case AGENT_STATE_PATROL:
            switch (squadState) {
            case GUARD_SQUAD_STATE_CALM:
                // It has arrived at its patrol clip's point when the point rests, a pause on the route
                if (self->patrolPlayer) {
                    if (self->followState == FOLLOW_ARRIVED) {
                        next = AGENT_STATE_IDLE;
                    }
                } else {
                    next = AGENT_STATE_IDLE;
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
        case AGENT_STATE_IDLE:
            switch (squadState) {
            case GUARD_SQUAD_STATE_CALM:
                if (self->patrolPlayer && self->followState == FOLLOW_MOVING) {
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
            case GUARD_SQUAD_STATE_CALM:
                next = AGENT_STATE_GIVE_UP_SEARCH;
                break;
            case GUARD_SQUAD_STATE_SEARCHING:
                if (HasAgentReachedPathEnd(self)) {
                    next = AGENT_STATE_SEARCH;
                }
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
                if (!self->pathValid) {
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
            case GUARD_SQUAD_STATE_CALM:
                if (!self->statePlayer) {
                    next = AGENT_STATE_RETURN;
                }
                break;
            case GUARD_SQUAD_STATE_SEARCHING:
                next = AGENT_STATE_GO_TO_SEARCH;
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
                } else if (self->stateClips[AGENT_STATE_ATTACK].obj && self->descriptor()->canAttackTarget(self)) {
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
                if (self->stateClips[AGENT_STATE_ATTACK].obj && self->descriptor()->canAttackTarget(self)) {
                    next = AGENT_STATE_ATTACK;
                } else if (!self->pathValid && self->stateClips[AGENT_STATE_CHASE].obj) {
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

// Whether two points are less than a distance apart in the ground plane (x and y).
static inline s32 IsNearerOnGround(Vu0::Vec a, Vu0::Vec b, f32 distance)
{
    return Vu0::ToFloat(Vu0::LengthXY(Vu0::Sub(a, b))) < distance;
}

// Whether two points are farther apart than a distance in the ground plane.
static inline s32 IsFartherOnGround(Vu0::Vec a, Vu0::Vec b, f32 distance)
{
    return Vu0::ToFloat(Vu0::LengthXY(Vu0::Sub(a, b))) > distance;
}

// Sets the point the agent heads for. A path it has stays good until the goal has moved more than
// g_agentGoalReplanDistance from the path's end.
void SetAgentGoalPoint(Agent* self, Vec4* point)
{
    self->goalPoint = *point;
    Vec4 snapped = self->goalPoint;
    if (self->pathGraph) {
        SnapPointToPointGraphObject(self->pathGraph, &snapped, &snapped);
    }
    if (self->pathValid
        && IsFartherOnGround(Vu0::Vec::Of(self->snappedGoal), Vu0::Vec::Of(snapped), g_agentGoalReplanDistance)) {
        self->pathValid = 0;
    }
    if (!self->pathValid) {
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
    if (candidate->partUntouchable) {
        if (!(candidate->desc->flags & CLASS_FLAG_LIQUID_VOLUME)) {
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

#define AGENT_LEAP_LENGTH_STEP 100.0f       // how much further each try for a landing point leaps
#define AGENT_LANDING_PROBE_REACH 500.0f    // how far above and below the landing point its floor is looked for

// Plans the path to the goal, every g_agentPathRebuildInterval or at once if there is none: the length of a
// leap toward it, or a route through the path graph, or a straight line where there is no route. A route
// of more points than pathPoints holds is cut short; a later one goes on from there.
void BuildAgentPath(Agent* self)
{
    if (self->pathValid && !(g_agentPathRebuildInterval < g_gameClock.time - self->pathBuiltTime)) {
        return;
    }
    if (self->leapActive) {
        // The leap lands on the path graph, no nearer than half its length
        self->pathCount = 2;
        self->pathPoints[0] = self->worldPos;
        u128 start = Vu0::Q(self->worldPos);
        f32 leapLength = fabsf(self->leapSpan);
        u128 goal = Vu0::Q(self->snappedGoal);
        f32 goalDistance = Vu0::ToFpuFloat(Vu0::LengthXY(Vu0::Sub(goal, start)));
        Vec4 leapEnd;
        if (leapLength < goalDistance) {
            f32 fraction = leapLength / goalDistance;
            Vu0::Q(leapEnd) = Vu0::PointBetweenEndFirst(start, goal, fraction);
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
        while (IsNearerOnGround(Vu0::Vec::Of(landing), Vu0::Vec::Of(self->worldPos), reach)) {
            leapLength = MinF(leapLength + AGENT_LEAP_LENGTH_STEP, goalDistance);
            f32 fraction = leapLength / goalDistance;
            Vu0::Q(landing) = Vu0::PointBetweenEndFirst(self->worldPos, self->snappedGoal, fraction);
            SnapPointToPointGraphObject(self->pathGraph, &landing, &landing);
        }
        // The floor there, as high as the agent then stands
        PushBackMemoryMark();
        Vec4 probeBelow;
        Vec4 probeAbove;
        ColliderSpan span;
        s32 foundCount;
        Collider** found;
        Vu0::Set(probeBelow, Vu0::MulAddX(Vu0::Q(landing), Vu0::Q(g_unitZVector), Vu0::Scalar(-AGENT_LANDING_PROBE_REACH)));
        Vu0::Set(probeAbove, Vu0::MulAddX(Vu0::Q(landing), Vu0::Q(g_unitZVector), Vu0::Scalar(AGENT_LANDING_PROBE_REACH)));
        GatherCollidersInBox(self->world, self, &probeBelow, &probeAbove, IsAgentLandingSurface, self, &foundCount, &found);
        if (FindFirstColliderOnSegment(NEAREST_SPAN_SKIP_START, &probeAbove, &probeBelow, foundCount, found, &span)) {
            f32 footHeight = -self->mesh.verts[self->probeIndex].z - 1.0f;
            if (self->contactsDisabled) {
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

    while (self->pathIndex < self->pathCount
           && !IsFartherOnGround(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(self->pathPoints[self->pathIndex]),
                             g_agentPathPointReachDistance)) {
        self->pathIndex++;
    }
    Vec4 dir;
    if (self->pathIndex < self->pathCount) {
        Vu0::Set(dir, Vu0::Sub(Vu0::Q(self->pathPoints[self->pathIndex]), Vu0::Q(self->worldPos)));
    } else {
        Vu0::Set(dir, Vu0::Sub(Vu0::Q(self->pathPoints[self->pathCount - 1]), Vu0::Q(self->pathPoints[self->pathCount - 2])));
    }
    f32 yaw;
    if (Vu0::ToFloat(Vu0::LengthXY(Vu0::Q(dir))) > 1.0f) {
        yaw = ArctangentOfRatio(dir.y, dir.x);
    } else {
        yaw = self->heading;
    }
    f32 pitch;
    if (!self->flies) {
        pitch = 0.0f;
    } else {
        f32 goalDistance = Vu0::DistanceXY(self->snappedGoal, self->worldPos);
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
            g_agentPitchDistanceLimits.Limit(g_agentPitchDistanceCoefficients.Eval(goalDistance));
        f32 heightFactor = g_agentPitchHeightLimits.Limit(g_agentPitchHeightCoefficients.Eval(fabsf(height)));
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
        if (onEntry) {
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
        if (onEntry) {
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
    } else {
        *out = 0;
    }
}

// Keeps the patrol animation from placing the agent, which walks after it by itself instead.
static inline void SetPatrolPoseSelfDriven(Agent* self)
{
    PoseSource* source = FindAnimationPlayerPoseSource(self->patrolPlayer, GetEffectiveObjectId(self));
    if (source == self->positionSource) {
        source->positionMode = POSE_SOURCE_MODE_SELF_DRIVEN;
    }
    if (source == self->rotationSource) {
        source->rotationMode = POSE_SOURCE_MODE_SELF_DRIVEN;
    }
}

// Plays the animation of the patrol stop, with the agent in the place of the stop. The animation does not
// place the agent; the agent walks after it (UpdateAgentState).
void PlayAgentPatrolStopAnimation(Agent* self)
{
    if (self->patrolStop->animation) {
        TargetBinding binding;
        binding.key = self->patrolStop->id;
        binding.object = self;
        CreateAnimationPlayer(self->patrolStop->animation, self, 1, &binding, ANIMATION_PLAYER_FOLLOW_CURVES,
                              &self->patrolPlayer, 0.0f, 1.0f);
        AddAnimationPlayerListener(self->patrolPlayer, self->patrolStop);
        SetPatrolPoseSelfDriven(self);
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
            ComputePatrolSteering(self, &heading, &pitch, &speed);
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
    void* args[2];
    args[0] = &oldState;
    args[1] = &self->state;
    TriggerScriptEvent(self, SCRIPT_EVENT_AGENT_STATE_CHANGED, ARRAY_COUNT(args), args);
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

// Takes the attack parts out of the world until the next attack uses them.
static inline void RemoveAgentAttackParts(Agent* self)
{
    for (s32 i = 0; i < self->attackPartCount; i++) {
        // Bug: does not test for a part that StartAgent did not find. Nor do CollideAgentWithObject and
        // HitAttackContacts.
        self->attackParts[i].part->desc->removeFromParent(self->attackParts[i].part);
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
    RemoveAgentAttackParts(self);
    switch (self->state) {
    case AGENT_STATE_PATROL:
        // Remember where the patrol is left. Idle keeps the clip playing
        if (self->patrolPlayer && nextState != AGENT_STATE_IDLE) {
            self->patrolSavedTime = self->patrolPlayer->time;
            self->patrolSavedSpeed = self->patrolPlayer->speed;
            StopAndClearAnimationPlayer(&self->patrolPlayer);
        }
        break;
    case AGENT_STATE_PATROL_ACTION:
        // Hand the stop back; the patrol goes on from where it was reached
        StopAndClearAnimationPlayer(&self->patrolPlayer);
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
        StopAndClearAnimationPlayer(&self->statePlayer);
        self->requestBits &= ~AGENT_REQUEST_END_STATE_CLIP;
    }
}

// How far through a state's clip starts, 0 to 1. The first IDLE starts at startPhase, or at random when that is
// negative. The last clip, or one of its group, goes on from where that was. Any other starts at 0.
static inline f32 ChooseClipStartPhase(Agent* self, Animation* clip)
{
    f32 phase;
    if (self->state == AGENT_STATE_IDLE && self->usesStartPhase) {
        phase = self->startPhase >= 0.0f ? self->startPhase : RandomFloatInRange(0.0f, 1.0f);
    } else if (!self->lastClip) {
        phase = 0.0f;
    } else if (clip == self->lastClip) {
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
    return phase;
}

// Plays clip on the agent as the clip of its state.
static inline void PlayAgentStateClip(Agent* self, Animation* clip, s32 previousState)
{
    f32 phase = ChooseClipStartPhase(self, clip);
    s32 playMode = ANIMATION_PLAYER_FOLLOW_CURVES;
    if (phase != 0.0f) {
        playMode |= ANIMATION_PLAYER_SEEK_EVENTS;
    }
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

// Defeats the agent: it drops its reward, leaves its patrol stops and its target, and fades out once clip,
// which may be null, has ended.
static inline void DefeatAgent(Agent* self, Animation* clip)
{
    Vec4 dropPoint;
    s32 count;
    BaseObject** stops;
    TransformPointBetweenFrames(self, NULL, &self->coinDropOffset, &dropPoint);
    DropRewardPickups(&g_assistController, &dropPoint, self->coinDropCount, self->coinDropSkipsAssist);
    InitContactPairFlags(g_currentWorld, self);
    // The other guards no longer wait for it at the stops of its patrol
    if (self->patrolClip) {
        PushBackMemoryMark();
        GatherAnimationEventObjects(self->patrolClip, self, &count, &stops);
        for (s32 i = 0; i < count; i++) {
            PatrolStop* stop = (PatrolStop*)stops[i];
            RemovePatrolStopFromGroup(stop->group, stop);
        }
        PopBackMemoryMark();
    }
    SetFlagTableBit(&g_flagTable, self->defeatedFlagIndex);
    if (self->target) {
        self->target->desc->removeListener(self->target, self);
        self->target = NULL;
    }
    if (self->fadesOut) {
        f32 fadeDelay = self->fadeDelay;
        if (clip) {
            fadeDelay += clip->length;
        }
        FadeOutPlacedObject(self, fadeDelay);
    }
    self->contactsDisabled = 1;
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
            SetPatrolPoseSelfDriven(self);
        }
        break;
    case AGENT_STATE_DEFEATED:
        DefeatAgent(self, clip);
        break;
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
        PlayAgentStateClip(self, clip, previousState);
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

// The clip the level gives the agent for a kind of attack, null for that of its state. The one added last counts.
static inline Animation* FindAgentHitClip(Agent* self, ObjectEvent* ev)
{
    Animation* hitClip = NULL;
    for (s32 i = self->hitClipCount; --i >= 0;) {
        AgentHitClip* choice = &self->hitClips[i];
        if (choice->attackMask & ev->attackMask) {
            hitClip = choice->clip;
            break;
        }
    }
    return hitClip;
}

// Sets the hit effects off at the height of the hit, away from the attacker.
static inline void SpawnAgentHitEffects(Agent* self, ObjectEvent* ev)
{
    ObjectMessage msg;
    msg.flags = SPAWN_MESSAGE_DIRECTION | SPAWN_MESSAGE_POINT;
    msg.point = self->worldPos;
    msg.point.z = ev->pos.z;
    if (ev->source && (ev->source->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
        Vu0::Q(msg.direction) =
            Vu0::Normalize(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(ev->source->worldPos)));
    } else {
        Vu0::Set(msg.direction, Vu0::NormalizeOr(Vu0::Q(ev->velocity), Vu0::Q(g_unitXVector)));
    }
    self->hitEffect->desc->receiveMessage(self->hitEffect, &msg);
}

// Takes a hit, unless it is immune or its own projectile made it: the agent turns to face where the hit
// came from, is hurt or defeated, and has its hit effects spawned.
s32 HandleAgentObjectEvent(Agent* self, ObjectEvent* ev)
{
    if (self->immuneToHits
        || (self->projectilePool && (ev->source->desc->flags & CLASS_FLAG_COLLIDER)
            && IsObjectInPool(self->projectilePool, (Collider*)ev->source))) {
        return 1;
    }
    s32 handled = HandleColliderObjectEvent(self, ev);
    if (!handled || !(ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE)) {
        return handled;
    }
    Animation* hitClip = FindAgentHitClip(self, ev);
    if (self->facesHits && Vu0::ToFloat(Vu0::Length(Vu0::Q(ev->velocity))) > 0.0001f) {
        self->facingLocked = 0;
        f32 turn = WrapAngle(ArctangentOfRatio(-ev->velocity.y, -ev->velocity.x) - self->heading);
        SetAgentFacingAngles(self, WrapAngle(self->heading + turn * self->hitTurnFraction), self->pitch);
        TurnCharacterTowardHeading(self);
    }
    ChangeAgentState(self, self->hitsLeft > 0 ? AGENT_STATE_HURT : AGENT_STATE_DEFEATED, hitClip);
    if (self->hitEffect) {
        SpawnAgentHitEffects(self, ev);
    }
    SendHitNotice(self, ev->source);
    return handled;
}

// Turns a hit request into the event an attack makes: a hit that makes it sink counts as a jump attack, the
// hit of an explosive as a projectile's, and any other as the cane's.
s32 ApplyHitToAgent(Agent* self, HitRequest* request)
{
    ObjectEvent event;

    if (self->descriptor()->isImmuneToHit(self, request->kind)) {
        return 0;
    }
    event.Clear();
    event.source = request->source;
    event.target = self;
    if (request->kind == HIT_KIND_SINK) {
        event.attackMask = ATTACK_KIND_JUMP_ATTACK;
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
                StopAndClearAnimationPlayer(&self->statePlayer);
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
    Vec4 target = self->pathPoints[MinInt(self->pathIndex, self->pathCount - 1)];
    Vec4 toTarget;
    Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(target), Vu0::Q(self->worldPos));
    f32 dist = Vu0::DistanceXY(target, self->worldPos);
    f32 fraction = ClampToRange(&self->leapFractionRange, dist / fabsf(self->leapSpan));
    f32 time = fraction * self->leapDuration;
    // The launch velocity that lands there under gravity: distance / time - gravity * time / 2
    Vec4 vel;
    Vu0::Q(vel) = Vu0::MulXSum(Vu0::Q(toTarget), Vu0::Scalar(1.0f / time), Vu0::Q(self->gravity), Vu0::Scalar(time * -0.5f));
    self->descriptor()->setVelocity(self, &vel);
    self->leapLandTime = g_gameClock.time + time;
    self->leapEndPoint = target;
    Vu0::Q(self->leapEndVelocity) = Vu0::MulAddX(Vu0::Q(vel), Vu0::Q(self->gravity), Vu0::Scalar(time));
    if (Vu0::ToFpuFloat(Vu0::LengthXY(Vu0::Q(toTarget))) > 1.0f) {
        f32 heading = ArctangentOfRatio(toTarget.y, toTarget.x);
        if (self->leapSpan < 0.0f) {
            heading += PI;
        }
        SetAgentFacingAngles(self, heading, 0.0f);
        Vu0::Q(self->headingVelocity) = Vu0::RotateTransposedVecRows(self->headingMatrix, Vu0::Negate(Vu0::Q(vel)));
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

// Times the agent's taunt after a hit on receiver: the nearest guard of those that will taunt goes first, the others
// after it over the rest of tauntDelayRange.
static inline void ScheduleAgentTaunt(Agent* self, Collider* receiver, Collider* source)
{
    Agent* found[32];
    f32 dist = Vu0::Distance(self->worldPos, receiver->worldPos);
    s32 count = 0;
    s32 nearer = 0;
    s32 n = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_AGENT, NULL, ARRAY_COUNT(found), found);
    for (s32 i = 0; i < n; i++) {
        Agent* mate = found[i];
        if (mate == self || !ShouldAgentTauntAfterHit(mate, receiver, source)) {
            continue;
        }
        count++;
        nearer += Vu0::Distance(mate->worldPos, receiver->worldPos) < dist;
    }
    if (nearer == 0) {
        self->tauntTime = g_gameClock.time + self->tauntDelayRange.lo;
    } else {
        f32 share = RandomFloatInRange((f32)(nearer - 1) / (f32)count, (f32)nearer / (f32)count);
        self->tauntTime = g_gameClock.time + (1.0f - share) * self->tauntDelayRange.lo + share * self->tauntDelayRange.hi;
    }
}

// The patrol has reached a stop, where the agent acts from the next update on. If the stop is one of a group, the
// guard waits there until every stop of the group has its guard (UpdatePatrolStopGroup), unless its squad is already
// waiting for another group.
static inline void StopAgentAtPatrolStop(Agent* self, PatrolStop* reachedStop)
{
    self->patrolStop = reachedStop;
    reachedStop->desc->addListener(reachedStop, self);
    self->requestBits |= AGENT_REQUEST_CHANGE_STATE;
    self->requestedState = AGENT_STATE_PATROL_ACTION;
    s32 state;
    if (self->patrolStop->groupId != OBJECT_ID_NONE && self->squad) {
        if (self->squad->waitingStopGroupId == OBJECT_ID_NONE) {
            self->squad->waitingStopGroupId = self->patrolStop->groupId;
        }
        state = self->squad->waitingStopGroupId == self->patrolStop->groupId ? PATROL_STOP_READY : PATROL_STOP_ON;
    } else {
        state = PATROL_STOP_ON;
    }
    SetPatrolStopState(self->patrolStop, state);
}

void HandleAgentNotification(Agent* self, s32 kind, ObjectNotice* notice)
{
    HandleControllableNotification(self, kind, notice);
    switch (kind) {
    case OBJECT_NOTIFY_ANIMATION_ENDED:
        if ((void*)notice == self->statePlayer) {
            self->requestBits |= AGENT_REQUEST_END_STATE_CLIP;
        } else if ((void*)notice == self->patrolPlayer) {
            // Bug: patrolPlayer plays the animation of a patrol stop too, so the end of one that holds there also takes
            // the patrol away. The guard then goes back to where it started and stays there.
            SetAgentPatrolClip(self, NULL);
        }
        break;
    case OBJECT_NOTIFY_ANIMATION_OBJECT:
        if (notice->player == self->patrolPlayer) {
            StopAgentAtPatrolStop(self, (PatrolStop*)notice->reached);
        }
        break;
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
            PositionCurve* curve = anim->rootMotionTrack->pos;
            curve->vt->evaluate(curve, self, notice->time, player->speed, 0, NULL, &trackVel);
            Vu0::Q(self->headingVelocity) = Vu0::Negate(Vu0::Q(trackVel));
            Vu0::Q(trackVel) = Vu0::RotateVecRows(self->headingMatrix, Vu0::Q(trackVel));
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
            if (self->loopsUntilLanding) {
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
        if (notice->object == self && self->loopsUntilLanding) {
            self->descriptor()->landLeap(self);
        }
        break;
    case OBJECT_NOTIFY_HIT: {
        HitNotice* hit = (HitNotice*)notice;
        Collider* receiver = (hit->receiver->desc->flags & CLASS_FLAG_COLLIDER) ? hit->receiver : NULL;
        Collider* source = (hit->source->desc->flags & CLASS_FLAG_COLLIDER) ? (Collider*)hit->source : NULL;
        if (ShouldAgentTauntAfterHit(self, receiver, source)) {
            ScheduleAgentTaunt(self, receiver, source);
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
    if ((target->desc->flags & CLASS_FLAG_CONTROLLABLE) && target->descriptor()->getHitPhase(target) != HIT_PHASE_NONE) {
        return 0;
    }
    f32 dist = Vu0::Distance(self->worldPos, target->worldPos);
    if (!IsInsideRange(&self->attackRange, dist)) {
        return 0;
    }
    f32 bearing = fabsf(ComputeAgentTargetBearing(self));
    f32 bearingScale = g_unitRange.Limit(g_agentAttackBearingCurve.Eval(dist));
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
    if (self->hitClipCount < ARRAY_COUNT(self->hitClips)) {
        AgentHitClip* hitClip = &self->hitClips[self->hitClipCount++];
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
    for (s32 i = 0; i < AGENT_STATE_COUNT; i++) {
        IdObjectSlot* slot = &self->stateClips[i];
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
            slot->obj = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS, slot->id, self);
            if (slot->obj) {
                StartAndDetachObject(slot->obj);
            }
        }
    }
}

// Adds a part of the agent that hits its target with a HitKind while an attack has it out.
void AddAgentAttackPart(Agent* self, s32 id, s32 hitKind)
{
    if (self->attackPartCount < ARRAY_COUNT(self->attackParts)) {
        AgentAttackPart* part = &self->attackParts[self->attackPartCount++];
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
        chosen = self->decoyTarget;
    } else if (self->hasAssignedTarget) {
        chosen = self->assignedTarget;
    } else {
        chosen = GetActiveControllable();
    }
    Controllable* active = GetActiveControllable();
    if (active && active == chosen && active->descriptor()->getHitPhase(active) == HIT_PHASE_DOWN) {
        chosen = NULL;
    }
    if (chosen == self->target) {
        return chosen;
    }
    if (self->target) {
        self->target->desc->removeListener(self->target, self);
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
    Vec4 groundVelocity;
    Vec4 here;
    Vec4 there;
    s32 n = GatherObjectsWithId(self->world, OBJECT_SEARCH_WORLD, self->assignedTargetId, NULL, ARRAY_COUNT(found), found);
    PlacedObject* pick = NULL;
    f32 bestDistSq = F32_MAX;
    groundVelocity = self->velocity;
    groundVelocity.z = 0.0f;
    Vu0::V(here) = Vu0::MulAddX(Vu0::Vec::Of(self->pos), Vu0::Vec::Of(groundVelocity), Vu0::Vec::LoadScalar(g_agentLeadTime));
    for (s32 i = 0; i < n; i++) {
        PlacedObject* candidate = found[i];
        groundVelocity = candidate->velocity;
        groundVelocity.z = 0.0f;
        Vu0::V(there) = Vu0::MulAddX(Vu0::Vec::Of(candidate->pos), Vu0::Vec::Of(groundVelocity),
                                     Vu0::Vec::LoadScalar(g_agentLeadTime));
        f32 distSq = Vu0::DistanceSquared(here, there);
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

void SetAgentDecoyTarget(Agent* self, PlacedObject* decoy)
{
    self->decoyTarget = decoy;
}

// An agent on its feet is held by the ground alone and slides along everything else; one that is down drags on all it
// touches, though on level ground only in the half-step solve (ClampAgentContactLimit).
void ComputeAgentContactMaterial(Agent* self, BodyContact* out, s32 side)
{
    if (self->contactsDisabled) {
        out->friction = g_agentDisabledContactFriction;
        out->bounce = g_agentDisabledContactBounce;
    } else if (self->descriptor()->isGroundContact(self, out, side)) {
        out->friction = self->groundFriction;
        out->bounce = 0.0f;
    } else {
        out->friction = 0.0f;
        out->bounce = 0.0f;
    }
}

// While the agent is down, sets the limit on the friction of level ground to 0 in the velocity solve.
void ClampAgentContactLimit(Agent* self, s32 flags, ActiveSetItem* item)
{
    ClampCharacterContactLimit(self, flags, item);
    if (self->contactsDisabled && (flags & SOLVE_VELOCITY) && (flags & SOLVE_ITEM_FRICTION)
        && item->contact->normal.z > FLOOR_MIN_NORMAL_Z) {
        item->limit = 0.0f;
    }
}

void SetAgentAttackAngleDegrees(Agent* self, f32 degrees)
{
    self->attackAngleLimit = degrees * RADIANS_PER_DEGREE;
}

// Adds an alarm that the agent's squad sounds when it is alerted, and silences once it is calm again.
void AddAgentAlarm(Agent* self, Alarm* alarm)
{
    AddGuardSquadAlarm(self->squad, alarm);
}

// Adds four clips made to be played in turn: one starts as far through as the last was left.
void AddAgentClipGroup(Agent* self, s32 id0, s32 id1, s32 id2, s32 id3)
{
    if (self->clipGroupCount < ARRAY_COUNT(self->clipGroups)) {
        AgentClipGroup* group = &self->clipGroups[self->clipGroupCount++];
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
    if (!self->contactsDisabled) {
        AddCharacterProbeContact(self, other, tree, contacts);
    }
    if (other != self->descriptor()->selectTarget(self)) {
        if (other->parent || !IsObjectOfKind(other, CLASS_DECOY)) {
            return;
        }
    }
    for (s32 i = 0; i < self->attackPartCount; i++) {
        AgentAttackPart* attackPart = &self->attackParts[i];
        if (IsObjectAttached(attackPart->part)) {
            if (other->isSphere) {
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
    ev->Clear();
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

// Hits a target that takes hit requests. The knock-back throws it the way the part moves, and up; a flying agent's
// knockdown drops it on the spot.
static inline void HitControllableWithAttackPart(Agent* self, Controllable* target, s32 hitKind, BodyContact* contact, s32 side)
{
    HitRequest request;
    Vec4 vel;
    InitHitRequest(&request, hitKind, self);
    switch (request.kind) {
    case HIT_KIND_KNOCKDOWN:
        if (self->flies) {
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
    target->descriptor()->applyHit(target, &request);
}

// The player wins an exchange of blows: an attack of his on the agent keeps him safe for
// AGENT_PLAYER_ATTACK_GRACE.
static inline void HitAttackContacts(Agent* self, PlacedObject* target)
{
    if (self->contactsDisabled || !self->attackContacts) {
        return;
    }
    if ((target == g_player || target == self->decoyTarget) && !self->ignoresAttackGrace && g_player->aimTarget
        && g_player->aimTarget->parent && g_player->aimTarget->parent->root == self) {
        switch (g_player->caneMode) {
        case PLAYER_CANE_MODE_FOREHAND:
        case PLAYER_CANE_MODE_BACKHAND:
        case PLAYER_CANE_MODE_FOREHAND_STANDING:
        case PLAYER_CANE_MODE_BACKHAND_STANDING:
            if (g_gameClock.time - g_player->caneModeStartTime < AGENT_PLAYER_ATTACK_GRACE) {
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
    for (BodyContact* contact = self->attackContacts; contact; contact = contact->next) {
        s32 side = GetContactEndOf(contact, self);
        s32 i;
        AgentAttackPart* attackPart;
        for (i = 0; i < self->attackPartCount; i++) {
            attackPart = &self->attackParts[i];
            if (attackPart->part == contact->end[side].part && IsObjectAttached(attackPart->part)) {
                break;
            }
        }
        if (i >= self->attackPartCount) {
            continue;
        }
        Collider* part = contact->end[1 - side].part;
        if (IsObjectOfKind(part, CLASS_CONTROLLABLE)) {
            HitControllableWithAttackPart(self, (Controllable*)part, attackPart->hitKind, contact, side);
        } else {
            ObjectEvent ev;
            InitAgentContactEvent(&ev, self, part);
            PartVelocityAtContact(contact, side, &ev.velocity);
            ev.attackMask = ATTACK_KIND_CANE;
            DeliverObjectEvent(&ev, 0, NULL);
        }
        // As RemoveAgentAttackParts
        for (i = 0; i < self->attackPartCount; i++) {
            self->attackParts[i].part->desc->removeFromParent(self->attackParts[i].part);
        }
        break;
    }
}

// Hits what the attack parts touched this frame, once: the parts then leave the world.
void DeliverAgentAttackHits(Agent* self)
{
    PlacedObject* target = self->descriptor()->selectTarget(self);
    if (!target) {
        // Bug: the contacts are kept. Once there is a target again, what they touched can still be hit, if the attack
        // part is in the world then.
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
    StopAndClearAnimationPlayer(&self->patrolPlayer);
    self->patrolClip = clip;
    if (GetAgentSquadState(self) == GUARD_SQUAD_STATE_CALM) {
        self->requestedState = AGENT_STATE_DECIDE;
        self->requestBits |= AGENT_REQUEST_CHANGE_STATE;
    }
    if (self->patrolClip) {
        FindNearestAnimationPathTime(self->patrolClip, self, 0.0f, &self->worldPos, &self->patrolSavedTime, NULL, NULL);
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

// Whether the agent's target is the player and he is hidden: invisible, at rest in a barrel, or sneaking along
// a wall that is on the agent's side of him and does not reveal him.
s32 IsPlayerHiddenFromAgent(Agent* self)
{
    Player* player = (Player*)self->descriptor()->selectTarget(self);
    if (!IsObjectOfKind(player, CLASS_PLAYER)) {
        return 0;
    }
    if (player->state != PLAYER_STATE_CONTEXT) {
        return 0;
    }
    Vec4 toPlayerStored;    // not read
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
        if (player->sneakCurve && player->sneakCurve->revealsPlayer) {
            return 0;
        }
        if (player->sneakPoint && player->sneakPoint->revealsPlayer) {
            return 0;
        }
        if (Vu0::ToFloat(Vu0::Dot(toPlayerCopy, Vu0::Q(player->worldRot.r[0]))) > 0.0f) {
            return 1;
        }
        break;
    case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
        if (player->sneakCurve && player->sneakCurve->revealsPlayer) {
            return 0;
        }
        if (player->sneakPoint && player->sneakPoint->revealsPlayer) {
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
