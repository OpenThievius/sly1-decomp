// SPDX-License-Identifier: CC0-1.0
// The file from 0x18FEF8 to 0x1907E0 (its .rodata from 0x24B610, its .data from 0x269B60): the
// seeking agent (class 0x0E), a guard that seeks its target along the point graph, with its
// states, goals, hits, objects and notifications. Both edges are choices. Its start is the cut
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

// The object a seeking agent of kind 0x10 keeps at 0xC2C: a method table, and at 0x618 the object
// pool IsObjectInPool looks a request's source up: the Turret whose StartTurret found it (the only
// writer of SeekingAgent::partner), its pool at 0x618.
typedef void (*ChildFn)(void* self);
struct SeekPartner {
    ChildFn* vtbl;
    u8 pad04[0x618 - 0x04];
    void* pool;             // 0x618: an ObjectPool (IsObjectInPool, ApplyHitToSeekingAgent)
};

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

// Initializes the agent with fadesOut and pushTurnFraction cleared.
void InitSeekingAgent(SeekingAgent* self)
{
    InitAgent(self);
    self->fadesOut = 0;
    self->pushTurnFraction = 0.0f;
}

// Starts the agent, resolves its links and five clips (ids 0xEF, 0x16C, 0x16D, 0x16A and 0x16B:
// remove, hurt and their alternates).
void StartSeekingAgent(SeekingAgent* self)
{
    StartAgent(self);
    ResolveObjectLinks(self, 2, g_seekingAgentStartLinks);
    self->data.keyAnimation = (Animation*)ResolveAgentClip(self, 0xEF);
    self->removeClip = (Animation*)ResolveAgentClip(self, 0x16C);
    self->hurtClip = (Animation*)ResolveAgentClip(self, 0x16D);
    self->removeClipAlt = (Animation*)ResolveAgentClip(self, 0x16A);
    self->hurtClipAlt = (Animation*)ResolveAgentClip(self, 0x16B);
}

// Called when the agent moves to a new state: sets up what the state needs (state 4 clears the
// target and object count, state 0x10 picks the hurt clip by the request kind, and so on) and then
// starts the animation clip (clipOverride, unless the state picks its own).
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
        if (self->requestKind == HIT_KIND_SINK) {
            clip = self->hurtClipAlt;
        } else {
            clip = self->hurtClip;
        }
        break;
    case AGENT_STATE_DEFEATED:
        if (self->requestKind == HIT_KIND_SINK) {
            clip = self->removeClipAlt;
        } else {
            clip = self->removeClip;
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

// After the agent's own leave handling: leaving state 0x10 calls the partner's method 0x54; leaving
// state 8 calls the agent's method 0x4F when keySceneMode is 1.
void LeaveSeekingAgentState(SeekingAgent* self, s32 mode)
{
    LeaveAgentState(self, mode);
    s32 state = self->state;
    if (state != AGENT_STATE_LOSE_TARGET) {
        if (state == AGENT_STATE_HURT) {
            SeekPartner* partner = (SeekPartner*)self->partner;
            if (partner != 0) {
                partner->vtbl[0x54](partner);
            }
        }
    } else {
        if (self->keySceneMode == 1) {
            self->desc05()->setMode(self, 0);
        }
    }
}

// Updates the agent's goal point from its state: in state 7 (when flag is set) it takes the
// position of the first attached object of its list; the other states choose it in their own way.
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

// Per-frame state handling of a seeking agent, by its state: state 7 turns toward the goal point,
// state 2 goes on with the general agent update when it has a patrol player, and the other states run
// their own checks and moves.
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
    // Defeated and hurt, held by a partner: face away from the partner, turned by a set angle.
    case AGENT_STATE_DEFEATED:
    case AGENT_STATE_HURT:
        if (self->requestInPool == 0) {
            break;
        }
        Vu0::Q(facing.r[0]) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(((PlacedObject*)self->partner)->worldPos));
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

// Blocked while BUTTON_CODE_FLAG_BLOCK_REQUESTS is set or the pad-select flag is held, else as the agent's
// own test decides.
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

// Refuses a request that method 0x4B blocks; otherwise records its kind and whether the requester
// (for kind 0) is in the partner's object pool, then lets the agent accept it.
s32 ApplyHitToSeekingAgent(SeekingAgent* self, HitRequest* request)
{
    if (self->desc05()->isImmuneToHit(self, request->kind)) {
        return 0;
    }
    self->requestInPool = 0;
    self->requestKind = request->kind;
    if (request->kind == HIT_KIND_KNOCKBACK && request->source != 0) {
        if (IsObjectInPool((ObjectPool*)((SeekPartner*)self->partner)->pool, request->source)) {
            self->requestInPool = 1;
        }
    }
    return ApplyHitToAgent(self, request);
}

// Sets hitsLeft to 1 when Sly has a lucky charm (HasLuckyCharm) and the request was not from the pool, else 0; runs
// the agent's event handling and, if it took the event, notifies the agent's method 0x0E with kind
// 0x17 and the event's source. Returns 1 when handled.
s32 HandleSeekingAgentObjectEvent(SeekingAgent* self, ObjectEvent* ev)
{
    HitNotice args;
    if (HasLuckyCharm() != 0 && self->requestInPool == 0) {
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

// True when the agent has a target state and at least one of its objects is attached; agents (kind
// 8) in state 0xB, and non-kind-9 ones in state 0xA, do not count.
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

// Always false in this class.
s32 CanSeekingAgentAttackTarget(void)
{
    return 0;
}

// Appends an attached object to the agent's list of up to 4 objects unless it is a kind-8 object in
// state 0xB; gives 1 when added.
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

// Stores the agent's state target.
void SetSeekingAgentStateTarget(SeekingAgent* self, void* value)
{
    self->stateTarget = (BaseObject*)value;
}

// Stores the agent's walk target.
void SetSeekingAgentTarget(SeekingAgent* self, void* value)
{
    self->walkTarget = (BaseObject*)value;
}

// Starts the switched collider's effect; with flag 0 also changes the agent to state 8 (clip keyAnimation).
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

// Handles the agent's notification and, for kind 0x13 from the agent's state player with code
// 0x53A, calls LoseLife.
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
