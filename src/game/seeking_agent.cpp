// SPDX-License-Identifier: CC0-1.0
// The file from 0x18FEF8 to 0x1907E0 (its .rodata from 0x24B610, its .data from 0x269B60): the
// seeking agent (class 0x0E), the friendly agent a turret covers (SeekingAgent, switched_collider.h),
// with its states, goals, hits, objects and notifications. Both edges are choices. Its start is the cut
// after the model part collider (model_part_collider.cpp, whose head gives the range). Retail
// shows no file edge between it and the point graph after it: the .rodata and .data run on with
// no padding of a file's own and no static initializer, so they could be one file. This file's
// last data is read by 0x1903F0 (g_seekingAgentStartLinks by StartSeekingAgent at 0x18FF28, its
// jump table at 0x24B610 by UpdateSeekingAgentState, which ends at 0x1903F0), and the point
// graph's first from 0x191570 (its literal at 0x24B64C by SnapPointToPointGraph there,
// g_turnAngleSearchOrder by FitStepToPointGraph at 0x191AC8), so the cut could lie at any
// function start from 0x1903F0 to 0x191570; it is at 0x1907E0, GetNeighborFace, where class 0x0E's
// methods end (matching/config/us/methods.tsv). Its name is ours, after the class. Written for
// this project from what retail's code does.
#include "common.h"
#include "class_id.h"
#include "hit_kind.h"
#include "button_code.h"
#include "object_link.h"
#include "globals.h"
#include "functions/base_object.h"
#include "functions/game_progress.h"
#include "functions/object_pool.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/switched_collider.h"
#include "functions/math_helpers.h"
#include "functions/world.h"
#include "functions/agent.h"
#include "functions/guard_squad.h"
#include "object_event.h"
#include "agent_state.h"
#include "attachment.h"

// Notification 0x13 (an animation marker reached): the player that sent it and the marker's id.
struct SourceNotice {
    s32 source;             // 0x00: the animation player
    u8 pad4[4];
    s32 markerId;           // 0x08
};

// The marker of a seeking agent's state player's clip that costs the player a life.
#define SEEK_MARKER_LOSE_LIFE 0x53A

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

ObjectLink g_seekingAgentStartLinks[2] = { { 0x20, 0x167, 0x59C }, { 0x20, 0x168, 0x5A0 } };

// Slot 0 of the seeking agent: the agent's set-up, but it does not fade out when defeated
// (fadesOut) and does not turn with a hit's push (pushTurnFraction 0).
void InitSeekingAgent(SeekingAgent* self)
{
    InitAgent(self);
    self->fadesOut = 0;
    self->pushTurnFraction = 0.0f;
}

// Slot 16 of the seeking agent: starts the agent, resolves its links and five clips: the key scene's
// (0xEF, keyAnimation) and the defeat and hurt clips, each with its alternate for a HIT_KIND_SINK
// hit (0x16C, 0x16D, 0x16A and 0x16B).
void StartSeekingAgent(SeekingAgent* self)
{
    StartAgent(self);
    ResolveObjectLinks(self, 2, g_seekingAgentStartLinks);
    self->data.keyAnimation = (Animation*)ResolveAgentClip(self, 0xEF);
    self->defeatClip = (Animation*)ResolveAgentClip(self, 0x16C);
    self->hurtClip = (Animation*)ResolveAgentClip(self, 0x16D);
    self->defeatClipSink = (Animation*)ResolveAgentClip(self, 0x16A);
    self->hurtClipSink = (Animation*)ResolveAgentClip(self, 0x16B);
}

// Slot 92 of the seeking agent, run as it enters a state: RETURN forgets its state target and its
// objects; HURT and DEFEATED play their own clips (the alternates for a HIT_KIND_SINK hit), and
// DEFEATED leaves its squad. Then the agent's entry runs with that clip (clipOverride otherwise),
// and in HURT and DEFEATED contacts stay on.
void EnterSeekingAgentState(SeekingAgent* self, s32 evt, Animation* clipOverride)
{
    Animation* clip = clipOverride;
    switch (self->state) {
    // Return: forget the target and the objects.
    case AGENT_STATE_RETURN:
        self->stateTarget = 0;
        self->objectCount = 0;
        break;
    // Hurt and defeated: their clips, by the request kind; defeated also leaves its squad.
    case AGENT_STATE_HURT:
        if (self->hitKind == HIT_KIND_SINK) {
            clip = self->hurtClipSink;
        } else {
            clip = self->hurtClip;
        }
        break;
    case AGENT_STATE_DEFEATED:
        if (self->hitKind == HIT_KIND_SINK) {
            clip = self->defeatClipSink;
        } else {
            clip = self->defeatClip;
        }
        if (self->squad != 0) {
            RemoveGuardSquadMember(self->squad, self);
        }
        break;
    }
    EnterAgentState(self, evt, clip);
    s32 state = self->state;
    if (state == AGENT_STATE_DEFEATED || state == AGENT_STATE_HURT) {
        self->contactsDisabled = 0;
    }
}

// Slot 91 of the seeking agent: after the agent's own leave handling, leaving HURT lets the turret
// that covers it recover from the hit (its slot 80, finishHit), and leaving LOSE_TARGET (the key
// scene StartSeekingAgentEffect started) ends the key scene (slot 79, mode 0) when it is in mode 1.
void LeaveSeekingAgentState(SeekingAgent* self, s32 mode)
{
    LeaveAgentState(self, mode);
    s32 state = self->state;
    if (state != AGENT_STATE_LOSE_TARGET) {
        if (state == AGENT_STATE_HURT) {
            Turret* partner = self->partner;
            if (partner != 0) {
                partner->desc05()->finishHit(partner);
            }
        }
    } else {
        if (self->keySceneMode == 1) {
            self->desc05()->setMode(self, 0);
        }
    }
}

// Slot 94 of the seeking agent: its goal point by state. On entering NOTICE, the first object of
// its list still attached; in RETURN, its walk target (or where it stands) unless a patrol clip
// leads it; in CHASE and FACE_TARGET, its state target; otherwise the agent's own goals.
void UpdateSeekingAgentGoal(SeekingAgent* self, s32 flag)
{
    Vec4 goal;

    switch (self->state) {
    // Notice: head for the first of its objects still attached.
    case AGENT_STATE_NOTICE:
        if (flag != 0) {
            s32 i;
            Agent** slot;
            for (i = 0, slot = self->objects; i < self->objectCount; slot++, i++) {
                Agent* object = *slot;
                if (IsObjectAttached(object) != 0) {
                    SetAgentGoalPoint(self, &object->worldPos);
                    break;
                }
            }
        }
        break;
    // Return: to its walk target (or stay) unless a patrol clip leads it.
    case AGENT_STATE_RETURN:
        if (self->patrolClip == 0) {
            if (self->walkTarget != 0) {
                GetObjectWorldPosition(self->walkTarget, &goal);
                SetAgentGoalPoint(self, &goal);
            } else {
                SetAgentGoalPoint(self, &self->worldPos);
            }
        } else {
            UpdateAgentGoal(self, flag);
        }
        break;
    // Chase and face target: the state's target.
    case AGENT_STATE_CHASE:
    case AGENT_STATE_FACE_TARGET:
        if (self->stateTarget != 0) {
            GetObjectWorldPosition(self->stateTarget, &goal);
            SetAgentGoalPoint(self, &goal);
        }
        break;
    default:
        UpdateAgentGoal(self, flag);
        break;
    }
}

// Slot 90 of the seeking agent, its per-frame state work: NOTICE faces the goal point; IDLE faces
// along its walk target (or toward the active switched collider) unless a patrol clip plays;
// FACE_TARGET faces along its state target; LOSE_TARGET faces the camera while the key scene's clip
// plays; HURT and DEFEATED, after a shot of the covering turret, face away from the turret, turned
// by 4 or 4.7 radians; the other states do the agent's work.
void UpdateSeekingAgentState(SeekingAgent* self)
{
    Mat3 facing;    // the rotation to face along: its first row is the heading
    f32 angle;

    switch (self->state) {
    // Notice: face the goal.
    case AGENT_STATE_NOTICE:
        FaceAgentTowardGoalPoint(self);
        break;
    // Idle: face along the walk target, or toward the active collider.
    case AGENT_STATE_IDLE:
        if (self->patrolPlayer != 0) {
            UpdateAgentState(self);
            break;
        }
        if (self->walkTarget != 0) {
            GetObjectWorldRotation(self->walkTarget, &facing);
            angle = ArctangentOfRatio(facing.r[0].y, facing.r[0].x);
            SetAgentFacingAngles(self, angle, 0.0f);
        } else {
            SwitchedCollider* other = (SwitchedCollider*)GetActiveSwitchedCollider();
            if (other == 0 || other == self) {
                break;
            }
            Vu0::Q(facing.r[0]) = Vu0::Sub(Vu0::Q(other->worldPos), Vu0::Q(self->worldPos));
            angle = ArctangentOfRatio(facing.r[0].y, facing.r[0].x);
            SetAgentFacingAngles(self, angle, 0.0f);
        }
        break;
    // Face target: face along the target.
    case AGENT_STATE_FACE_TARGET:
        if (self->stateTarget == 0) {
            break;
        }
        GetObjectWorldRotation(self->stateTarget, &facing);
        angle = ArctangentOfRatio(facing.r[0].y, facing.r[0].x);
        SetAgentFacingAngles(self, angle, 0.0f);
        break;
    // Lose target, while its key animation plays: face the camera.
    case AGENT_STATE_LOSE_TARGET:
        if ((void*)self->statePlayer->anim != self->data.keyAnimation) {
            break;
        }
        Vu0::Q(facing.r[0]) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(self->worldPos));
        angle = ArctangentOfRatio(facing.r[0].y, facing.r[0].x);
        SetAgentFacingAngles(self, angle, 0.0f);
        break;
    // Defeated and hurt by the covering turret's shot: face away from the turret, turned by a set angle.
    case AGENT_STATE_DEFEATED:
    case AGENT_STATE_HURT:
        if (self->hitByTurretShot == 0) {
            break;
        }
        Vu0::Q(facing.r[0]) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->partner->worldPos));
        angle = ArctangentOfRatio(facing.r[0].y, facing.r[0].x);
        if (self->state == AGENT_STATE_HURT) {
            angle = WrapAngle(angle + 4.0f);
        } else {
            angle = WrapAngle(angle + 4.7f);
        }
        SetAgentFacingAngles(self, angle, 0.0f);
        break;
    default:
        UpdateAgentState(self);
        break;
    }
}

// Slot 75 of the seeking agent: immune while BUTTON_CODE_FLAG_BLOCK_REQUESTS is set or the scene
// hold is set (IsPadSelectFlagHeld), else as the agent's own test decides.
s32 IsSeekingAgentImmuneToHit(SeekingAgent* self, s32 kind)
{
    if (g_buttonCodeFlags & BUTTON_CODE_FLAG_BLOCK_REQUESTS) {
        return 1;
    }
    if (IsPadSelectFlagHeld(self->world) == 0) {
        return IsAgentImmuneToHit(self, kind);
    }
    return 1;
}

// Slot 76 of the seeking agent: refuses a hit its slot 75 is immune to; otherwise records its kind
// and whether a HIT_KIND_KNOCKBACK came from the covering turret's pool (a stray shot), then hands
// it to the agent.
s32 ApplyHitToSeekingAgent(SeekingAgent* self, HitRequest* request)
{
    if (self->desc05()->isImmuneToHit(self, request->kind)) {
        return 0;
    }
    self->hitByTurretShot = 0;
    self->hitKind = request->kind;
    if (request->kind == HIT_KIND_KNOCKBACK && request->source != 0) {
        if (IsObjectInPool(self->partner->pool, request->source)) {
            self->hitByTurretShot = 1;
        }
    }
    return ApplyHitToAgent(self, request);
}

// Slot 45 of the seeking agent: it survives a hit (hitsLeft 1, so HURT) only while Sly wears a
// lucky charm (HasLuckyCharm) and the hit was not the turret's own shot; otherwise it is defeated.
// After the agent's handling it sends itself OBJECT_NOTIFY_HIT once more with the event's source.
s32 HandleSeekingAgentObjectEvent(SeekingAgent* self, ObjectEvent* ev)
{
    HitNotice args;
    if (HasLuckyCharm() != 0 && self->hitByTurretShot == 0) {
        self->hitsLeft = 1;
    } else {
        self->hitsLeft = 0;
    }
    if (HandleAgentObjectEvent(self, ev) == 0) {
        return 0;
    }
    args.receiver = self;
    args.source = ev->source;
    self->desc->sendNotification(self, OBJECT_NOTIFY_HIT, &args);
    return 1;
}

// Slot 87 of the seeking agent, its sight test: true while it has a state target and an object of
// its list is still attached, an agent among them counting only when not defeated (nor, unless a
// flashlight guard, taunting); otherwise it drops the state target. Its squad is alerted, and it
// heads for the state target (CHASE), only while there is something there to deal with.
s32 HasAttachedSeekingTarget(SeekingAgent* self)
{
    s32 i;
    if (self->stateTarget != 0) {
        for (i = 0; i < self->objectCount; i++) {
            Agent* object = self->objects[i];
            if (IsObjectOfKind(object, CLASS_AGENT) != 0) {
                s32 objectState = object->state;
                if (objectState == AGENT_STATE_DEFEATED) {
                    continue;
                }
                if (IsObjectOfKind(object, CLASS_FLASHLIGHT_AGENT) == 0 && objectState == AGENT_STATE_TAUNT) {
                    continue;
                }
            }
            if (IsObjectAttached(object) != 0) {
                break;
            }
        }
        if (i < self->objectCount) {
            return 1;
        }
        self->stateTarget = 0;
    }
    return 0;
}

// Slot 93 of the seeking agent: it never attacks.
s32 CanSeekingAgentAttackTarget(void)
{
    return 0;
}

// Script built-in: appends an attached object to the agent's list of up to 4, unless it is a
// defeated agent; gives 1 when added.
s32 AddSeekingAgentObject(SeekingAgent* self, Agent* item)
{
    if (item != 0 && IsObjectAttached(item) != 0) {
        if (IsObjectOfKind(item, CLASS_AGENT) == 0 || item->state != AGENT_STATE_DEFEATED) {
            s32 count = self->objectCount;
            if ((u32)count < 4) {
                self->objects[count] = item;
                self->objectCount = count + 1;
                return 1;
            }
        }
    }
    return 0;
}

// Script setter: the frame CHASE heads for and FACE_TARGET faces along.
void SetSeekingAgentStateTarget(SeekingAgent* self, void* value)
{
    self->stateTarget = (BaseObject*)value;
}

// Script setter: the frame RETURN heads for and IDLE faces along.
void SetSeekingAgentTarget(SeekingAgent* self, void* value)
{
    self->walkTarget = (BaseObject*)value;
}

// Slot 78 of the seeking agent: starts the switched collider's effect; mode 0 also changes it to
// LOSE_TARGET with the key scene's clip (keyAnimation).
void StartSeekingAgentEffect(SeekingAgent* self, s32 flag, PlacedObject* extra)
{
    StartSwitchedColliderEffect(self, flag, extra);
    if (flag == 0) {
        ChangeAgentState(self, AGENT_STATE_LOSE_TARGET, self->data.keyAnimation);
    }
}

// Slot 77 of the seeking agent (class 0x0E): 1 while hurt, 2 once defeated, else 0.
s32 GetSeekingAgentStateKind(SeekingAgent* self)
{
    switch (self->state) {
    case AGENT_STATE_HURT: return 1;
    case AGENT_STATE_DEFEATED: return 2;
    }
    return 0;
}

// Slot 13 of the seeking agent: the agent's handling, then a SEEK_MARKER_LOSE_LIFE marker of its
// state clip costs the player a life (LoseLife).
void HandleSeekingAgentNotification(SeekingAgent* self, s32 code, SourceNotice* req)
{
    HandleAgentNotification(self, code, (AgentNotification*)req);
    if (code == OBJECT_NOTIFY_ANIMATION_MARKER) {
        if (req->source == (s32)self->statePlayer) {
            if (req->markerId == SEEK_MARKER_LOSE_LIFE) {
                LoseLife();
            }
        }
    }
}
