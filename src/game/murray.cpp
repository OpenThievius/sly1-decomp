// SPDX-License-Identifier: CC0-1.0
// Murray on foot (Murray, an agent), whom Sly covers from a turret.
#include "common.h"
#include "vu0.h"
#include "object_message.h"
#include "class_id.h"
#include "hit_kind.h"
#include "button_code.h"
#include "object_link.h"
#include "base_object.h"
#include "placed_object.h"
#include "controllable.h"
#include "camera.h"
#include "functions/base_object.h"
#include "functions/game_progress.h"
#include "functions/object_pool.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/world.h"
#include "functions/agent.h"
#include "functions/guard_squad.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/camera.h"
#include "functions/pad_input.h"
#include "object_event.h"
#include "agent_state.h"
#include "pose_source.h"
#include "level_data_ids.h"

ObjectLink g_murrayStartLinks[] = {
    { OBJECT_LINK_SEARCH_UNATTACHED, MURRAY_KEY_TRAIL_SOURCE0_ID, offsetof(Murray, collector.trailSources[0]) },
    { OBJECT_LINK_SEARCH_UNATTACHED, MURRAY_KEY_TRAIL_SOURCE1_ID, offsetof(Murray, collector.trailSources[1]) },
};

void InitMurray(Murray* self)
{
    InitAgent(self);
    self->fadesOut = 0;
    self->hitTurnFraction = 0.0f;
}

void StartMurray(Murray* self)
{
    StartAgent(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_murrayStartLinks), g_murrayStartLinks);
    self->collector.keyAnimation = ResolveAgentClip(self, KEY_COLLECTED_CLIP);
    self->defeatClip = ResolveAgentClip(self, MURRAY_DEFEAT_CLIP);
    self->hurtClip = ResolveAgentClip(self, MURRAY_HURT_CLIP);
    self->defeatClipSink = ResolveAgentClip(self, MURRAY_DEFEAT_SINK_CLIP);
    self->hurtClipSink = ResolveAgentClip(self, MURRAY_HURT_SINK_CLIP);
}

void EnterMurrayState(Murray* self, s32 previousState, Animation* clip)
{
    Animation* stateClip = clip;
    switch (self->state) {
    case AGENT_STATE_RETURN:
        self->coverSpot = NULL;
        self->threatCount = 0;
        break;
    case AGENT_STATE_HURT:
        if (self->hitKind == HIT_KIND_SINK) {
            stateClip = self->hurtClipSink;
        } else {
            stateClip = self->hurtClip;
        }
        break;
    case AGENT_STATE_DEFEATED:
        if (self->hitKind == HIT_KIND_SINK) {
            stateClip = self->defeatClipSink;
        } else {
            stateClip = self->defeatClip;
        }
        if (self->squad) {
            RemoveGuardSquadMember(self->squad, self);
        }
        break;
    }
    EnterAgentState(self, previousState, stateClip);
    s32 state = self->state;
    if (state == AGENT_STATE_DEFEATED || state == AGENT_STATE_HURT) {
        self->contactsDisabled = 0;
    }
}

// Once his hurt is over Sly's lucky charm is spent; once he has shown the key its scene ends.
void LeaveMurrayState(Murray* self, s32 nextState)
{
    LeaveAgentState(self, nextState);
    switch (self->state) {
    case AGENT_STATE_HURT: {
        Turret* turret = self->turret;
        if (turret) {
            turret->descriptor()->finishHit(turret);
        }
        break;
    }
    case AGENT_STATE_LOSE_TARGET:
        if (self->keySceneMode == KEY_SCENE_MODE_COLLECTING) {
            self->descriptor()->setKeySceneMode(self, KEY_SCENE_MODE_NONE);
        }
        break;
    }
}

// Startled, he looks at the first threat; then he runs for cover, and afterwards walks on.
void UpdateMurrayGoal(Murray* self, s32 onEntry)
{
    Vec4 goal;

    switch (self->state) {
    case AGENT_STATE_NOTICE:
        if (onEntry != 0) {
            for (s32 i = 0; i < self->threatCount; i++) {
                Agent* threat = self->threats[i];
                if (IsObjectAttached(threat)) {
                    SetAgentGoalPoint(self, &threat->worldPos);
                    break;
                }
            }
        }
        break;
    case AGENT_STATE_RETURN:
        if (!self->patrolClip) {
            if (self->walkTarget) {
                GetObjectWorldPosition(self->walkTarget, &goal);
                SetAgentGoalPoint(self, &goal);
            } else {
                SetAgentGoalPoint(self, &self->worldPos);
            }
        } else {
            UpdateAgentGoal(self, onEntry);
        }
        break;
    case AGENT_STATE_CHASE:
    case AGENT_STATE_FACE_TARGET:
        if (self->coverSpot) {
            GetObjectWorldPosition(self->coverSpot, &goal);
            SetAgentGoalPoint(self, &goal);
        }
        break;
    default:
        UpdateAgentGoal(self, onEntry);
        break;
    }
}

// How far from straight away from the turret he faces after one of its shots hits him, in radians.
#define MURRAY_SHOT_HURT_TURN 4.0f
#define MURRAY_SHOT_DEFEAT_TURN 4.7f

// Turns him: the way his place faces, to the camera as he shows the key, and away from a stray shot.
void UpdateMurrayState(Murray* self)
{
    switch (self->state) {
    case AGENT_STATE_NOTICE:
        FaceAgentTowardGoalPoint(self);
        break;
    case AGENT_STATE_IDLE:
        if (self->patrolPlayer) {
            UpdateAgentState(self);
            break;
        }
        if (self->walkTarget) {
            Mat3 facing;
            GetObjectWorldRotation(self->walkTarget, &facing);
            SetAgentFacingAngles(self, ArctangentOfRatio(facing.r[0].y, facing.r[0].x), 0.0f);
        } else {
            Controllable* other = GetActiveControllable();
            if (!other || other == self) {
                break;
            }
            Vec4 toOther;
            Vu0::Q(toOther) = Vu0::Sub(Vu0::Q(other->worldPos), Vu0::Q(self->worldPos));
            SetAgentFacingAngles(self, ArctangentOfRatio(toOther.y, toOther.x), 0.0f);
        }
        break;
    case AGENT_STATE_FACE_TARGET: {
        if (!self->coverSpot) {
            break;
        }
        Mat3 facing;
        GetObjectWorldRotation(self->coverSpot, &facing);
        SetAgentFacingAngles(self, ArctangentOfRatio(facing.r[0].y, facing.r[0].x), 0.0f);
        break;
    }
    case AGENT_STATE_LOSE_TARGET: {
        if (self->statePlayer->anim != self->collector.keyAnimation) {
            break;
        }
        Vec4 toCamera;
        Vu0::Q(toCamera) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(self->worldPos));
        SetAgentFacingAngles(self, ArctangentOfRatio(toCamera.y, toCamera.x), 0.0f);
        break;
    }
    case AGENT_STATE_DEFEATED:
    case AGENT_STATE_HURT: {
        if (self->hitByTurretShot == 0) {
            break;
        }
        Vec4 away;
        Vu0::Q(away) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->turret->worldPos));
        f32 angle = ArctangentOfRatio(away.y, away.x);
        if (self->state == AGENT_STATE_HURT) {
            angle = WrapAngle(angle + MURRAY_SHOT_HURT_TURN);
        } else {
            angle = WrapAngle(angle + MURRAY_SHOT_DEFEAT_TURN);
        }
        SetAgentFacingAngles(self, angle, 0.0f);
        break;
    }
    default:
        UpdateAgentState(self);
        break;
    }
}

s32 IsMurrayImmuneToHit(Murray* self, s32 hitKind)
{
    if (g_buttonCodeFlags & BUTTON_CODE_FLAG_INVINCIBLE) {
        return 1;
    }
    if (!IsPadSelectFlagHeld(self->world)) {
        return IsAgentImmuneToHit(self, hitKind);
    }
    return 1;
}

s32 ApplyHitToMurray(Murray* self, HitRequest* request)
{
    if (self->descriptor()->isImmuneToHit(self, request->kind)) {
        return 0;
    }
    self->hitByTurretShot = 0;
    self->hitKind = request->kind;
    if (request->kind == HIT_KIND_KNOCKBACK && request->source && IsObjectInPool(self->turret->pool, request->source)) {
        self->hitByTurretShot = 1;
    }
    return ApplyHitToAgent(self, request);
}

// Sly's lucky charm saves him from any hit but Sly's own.
s32 HandleMurrayObjectEvent(Murray* self, ObjectEvent* event)
{
    HitNotice notice;
    if (HasLuckyCharm() && self->hitByTurretShot == 0) {
        self->hitsLeft = 1;
    } else {
        self->hitsLeft = 0;
    }
    if (HandleAgentObjectEvent(self, event) == 0) {
        return 0;
    }
    notice.receiver = self;
    notice.source = event->source;
    self->desc->sendNotification(self, OBJECT_NOTIFY_HIT, &notice);
    return 1;
}

// Whether any of his threats is still in the world and still dangerous. An agent is not once it is defeated or
// taunts, though a flashlight guard is even while it taunts. With no threat left he leaves his cover.
s32 CanMurraySeeThreat(Murray* self)
{
    s32 i;
    if (self->coverSpot) {
        for (i = 0; i < self->threatCount; i++) {
            Agent* threat = self->threats[i];
            if (IsObjectOfKind(threat, CLASS_AGENT)) {
                s32 threatState = threat->state;
                if (threatState == AGENT_STATE_DEFEATED) {
                    continue;
                }
                if (!IsObjectOfKind(threat, CLASS_FLASHLIGHT_GUARD) && threatState == AGENT_STATE_TAUNT) {
                    continue;
                }
            }
            if (IsObjectAttached(threat)) {
                break;
            }
        }
        if (i < self->threatCount) {
            return 1;
        }
        self->coverSpot = NULL;
    }
    return 0;
}

s32 CanMurrayAttackTarget(Murray* self)
{
    return 0;
}

// Adds a threat, unless it is out of the world or defeated, or the list is full. Returns whether it was added.
s32 AddMurrayThreat(Murray* self, Agent* threat)
{
    if (threat && IsObjectAttached(threat) && (!IsObjectOfKind(threat, CLASS_AGENT) || threat->state != AGENT_STATE_DEFEATED)) {
        s32 count = self->threatCount;
        if ((u32)count < MURRAY_THREAT_CAPACITY) {
            self->threats[count] = threat;
            self->threatCount = count + 1;
            return 1;
        }
    }
    return 0;
}

void SetMurrayCoverSpot(Murray* self, BaseObject* spot)
{
    self->coverSpot = spot;
}

void SetMurrayWalkTarget(Murray* self, BaseObject* target)
{
    self->walkTarget = target;
}

// He holds up the key he has fetched.
void StartMurrayKeyScene(Murray* self, s32 mode, PlacedObject* object)
{
    StartControllableKeyScene(self, mode, object);
    if (mode == KEY_SCENE_START_COLLECTED) {
        ChangeAgentState(self, AGENT_STATE_LOSE_TARGET, self->collector.keyAnimation);
    }
}

s32 GetMurrayHitPhase(Murray* self)
{
    switch (self->state) {
    case AGENT_STATE_HURT:
        return HIT_PHASE_HURT;
    case AGENT_STATE_DEFEATED:
        return HIT_PHASE_DOWN;
    }
    return HIT_PHASE_NONE;
}

void HandleMurrayNotification(Murray* self, s32 kind, ObjectNotice* notice)
{
    HandleAgentNotification(self, kind, notice);
    if (kind == OBJECT_NOTIFY_ANIMATION_MARKER && notice->player == self->statePlayer
        && notice->code == MURRAY_MARKER_LOSE_LIFE) {
        LoseLife();
    }
}
