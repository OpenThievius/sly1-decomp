// SPDX-License-Identifier: CC0-1.0
// Murray (class 0x0E), the friendly agent a turret covers (Murray,
// switched_collider.h), with its states, goals, hits, objects and notifications. Its name is
// ours, after the class.
#include "common.h"
#include "object_message.h"
#include "class_id.h"
#include "hit_kind.h"
#include "button_code.h"
#include "object_link.h"
#include "base_object.h"
#include "placed_object.h"
#include "switched_collider.h"
#include "shapes.h"
#include "camera.h"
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
#include "functions/arctangent_of_ratio.h"
#include "functions/camera.h"
#include "functions/pad_input.h"
#include "object_event.h"
#include "agent_state.h"
#include "attachment.h"

// The marker of Murray's state player's clip that costs the player a life.
#define SEEK_MARKER_LOSE_LIFE 0x53A

ObjectLink g_murrayStartLinks[2] = { { OBJECT_LINK_SEARCH_UNATTACHED, 0x167, 0x59C }, { OBJECT_LINK_SEARCH_UNATTACHED, 0x168, 0x5A0 } };

// Murray's init method: the agent's set-up, but it does not fade out when defeated
// (fadesOut) and does not turn with a hit's push (pushTurnFraction 0).
void InitMurray(Murray* self)
{
    InitAgent(self);
    self->fadesOut = 0;
    self->pushTurnFraction = 0.0f;
}

// Murray's start method: starts the agent, resolves its links and five clips: the key
// scene's (0xEF, keyAnimation) and the defeat and hurt clips, each with its alternate for a
// HIT_KIND_SINK hit (0x16C, 0x16D, 0x16A and 0x16B).
void StartMurray(Murray* self)
{
    StartAgent(self);
    ResolveObjectLinks(self, 2, g_murrayStartLinks);
    self->data.keyAnimation = (Animation*)ResolveAgentClip(self, 0xEF);
    self->defeatClip = (Animation*)ResolveAgentClip(self, 0x16C);
    self->hurtClip = (Animation*)ResolveAgentClip(self, 0x16D);
    self->defeatClipSink = (Animation*)ResolveAgentClip(self, 0x16A);
    self->hurtClipSink = (Animation*)ResolveAgentClip(self, 0x16B);
}

// Murray's enter-state method: RETURN forgets its state target and its
// objects; HURT and DEFEATED play their own clips (the alternates for a HIT_KIND_SINK hit), and
// DEFEATED leaves its squad. Then the agent's entry runs with that clip (clipOverride otherwise),
// and in HURT and DEFEATED contacts stay on.
void EnterMurrayState(Murray* self, s32 evt, Animation* clipOverride)
{
    Animation* clip = clipOverride;
    switch (self->state) {
    // Return: forget the target and the objects.
    case AGENT_STATE_RETURN:
        self->stateTarget = NULL;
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
        if (self->squad != NULL) {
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

// Murray's leave-state method: after the agent's own leave handling, leaving HURT lets
// the turret that covers it recover from the hit (its hit recovery, finishHit), and leaving
// LOSE_TARGET (the key scene StartMurrayEffect started) ends the key scene (its setMode
// method) while it is collecting.
void LeaveMurrayState(Murray* self, s32 mode)
{
    LeaveAgentState(self, mode);
    s32 state = self->state;
    if (state != AGENT_STATE_LOSE_TARGET) {
        if (state == AGENT_STATE_HURT) {
            Turret* partner = self->partner;
            if (partner != NULL) {
                partner->descriptor()->finishHit(partner);
            }
        }
    } else {
        if (self->keySceneMode == KEY_SCENE_MODE_COLLECTING) {
            self->descriptor()->setMode(self, KEY_SCENE_MODE_NONE);
        }
    }
}

// Murray's goal update: its goal point by state. On entering NOTICE, the first object of
// its list still attached; in RETURN, its walk target (or where it stands) unless a patrol clip
// leads it; in CHASE and FACE_TARGET, its state target; otherwise the agent's own goals.
void UpdateMurrayGoal(Murray* self, s32 flag)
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
        if (self->patrolClip == NULL) {
            if (self->walkTarget != NULL) {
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
        if (self->stateTarget != NULL) {
            GetObjectWorldPosition(self->stateTarget, &goal);
            SetAgentGoalPoint(self, &goal);
        }
        break;
    default:
        UpdateAgentGoal(self, flag);
        break;
    }
}

// Murray's state update, its per-frame state work: NOTICE faces the goal point; IDLE
// faces along its walk target (or toward the active switched collider) unless a patrol clip plays;
// FACE_TARGET faces along its state target; LOSE_TARGET faces the camera while the key scene's clip
// plays; HURT and DEFEATED, after a shot of the covering turret, face away from the turret, turned
// by 4 or 4.7 radians; the other states do the agent's work.
void UpdateMurrayState(Murray* self)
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
        if (self->patrolPlayer != NULL) {
            UpdateAgentState(self);
            break;
        }
        if (self->walkTarget != NULL) {
            GetObjectWorldRotation(self->walkTarget, &facing);
            angle = ArctangentOfRatio(facing.r[0].y, facing.r[0].x);
            SetAgentFacingAngles(self, angle, 0.0f);
        } else {
            SwitchedCollider* other = (SwitchedCollider*)GetActiveSwitchedCollider();
            if (other == NULL || other == self) {
                break;
            }
            Vu0::Q(facing.r[0]) = Vu0::Sub(Vu0::Q(other->worldPos), Vu0::Q(self->worldPos));
            angle = ArctangentOfRatio(facing.r[0].y, facing.r[0].x);
            SetAgentFacingAngles(self, angle, 0.0f);
        }
        break;
    // Face target: face along the target.
    case AGENT_STATE_FACE_TARGET:
        if (self->stateTarget == NULL) {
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

// Murray's hit-immunity test: immune while BUTTON_CODE_FLAG_BLOCK_REQUESTS is set or the
// scene hold is set (IsPadSelectFlagHeld), else as the agent's own test decides.
s32 IsMurrayImmuneToHit(Murray* self, s32 kind)
{
    if (g_buttonCodeFlags & BUTTON_CODE_FLAG_BLOCK_REQUESTS) {
        return 1;
    }
    if (IsPadSelectFlagHeld(self->world) == 0) {
        return IsAgentImmuneToHit(self, kind);
    }
    return 1;
}

// Murray's hit handler: refuses a hit its hit-immunity test is immune to; otherwise
// records its kind and whether a HIT_KIND_KNOCKBACK came from the covering turret's pool (a stray
// shot), then hands it to the agent.
s32 ApplyHitToMurray(Murray* self, HitRequest* request)
{
    if (self->descriptor()->isImmuneToHit(self, request->kind)) {
        return 0;
    }
    self->hitByTurretShot = 0;
    self->hitKind = request->kind;
    if (request->kind == HIT_KIND_KNOCKBACK && request->source != NULL) {
        if (IsObjectInPool(self->partner->pool, request->source)) {
            self->hitByTurretShot = 1;
        }
    }
    return ApplyHitToAgent(self, request);
}

// Murray's event handler: it survives a hit (hitsLeft 1, so HURT) only while Sly wears a
// lucky charm (HasLuckyCharm) and the hit was not the turret's own shot; otherwise it is defeated.
// After the agent's handling it sends itself OBJECT_NOTIFY_HIT once more with the event's source.
s32 HandleMurrayObjectEvent(Murray* self, ObjectEvent* ev)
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

// Murray's sight test: true while it has a state target and an object of
// its list is still attached, an agent among them counting only when not defeated (nor, unless a
// flashlight guard, taunting); otherwise it drops the state target. Its squad is alerted, and it
// heads for the state target (CHASE), only while there is something there to deal with.
s32 HasAttachedSeekingTarget(Murray* self)
{
    s32 i;
    if (self->stateTarget != NULL) {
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
        self->stateTarget = NULL;
    }
    return 0;
}

// Murray's attack test: it never attacks.
s32 CanMurrayAttackTarget(void)
{
    return 0;
}

// Script built-in: appends an attached object to the agent's list of up to 4, unless it is a
// defeated agent; gives 1 when added.
s32 AddMurrayObject(Murray* self, Agent* item)
{
    if (item != NULL && IsObjectAttached(item) != 0) {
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
void SetMurrayStateTarget(Murray* self, BaseObject* value)
{
    self->stateTarget = value;
}

// Script setter: the frame RETURN heads for and IDLE faces along.
void SetMurrayTarget(Murray* self, BaseObject* value)
{
    self->walkTarget = value;
}

// Murray's startEffect method: starts the switched collider's effect; once collected it also
// changes to LOSE_TARGET with the key scene's clip (keyAnimation).
void StartMurrayEffect(Murray* self, s32 flag, PlacedObject* extra)
{
    StartSwitchedColliderEffect(self, flag, extra);
    if (flag == KEY_EFFECT_MODE_COLLECTED) {
        ChangeAgentState(self, AGENT_STATE_LOSE_TARGET, self->data.keyAnimation);
    }
}

// Murray's hit phase (class 0x0E): hurt while hurt, down once defeated, else none.
s32 GetMurrayStateKind(Murray* self)
{
    switch (self->state) {
    case AGENT_STATE_HURT: return HIT_PHASE_HURT;
    case AGENT_STATE_DEFEATED: return HIT_PHASE_DOWN;
    }
    return HIT_PHASE_NONE;
}

// Murray's notification handler: the agent's handling, then a SEEK_MARKER_LOSE_LIFE
// marker of its state clip costs the player a life (LoseLife).
void HandleMurrayNotification(Murray* self, s32 code, ObjectNotice* req)
{
    HandleAgentNotification(self, code, req);
    if (code == OBJECT_NOTIFY_ANIMATION_MARKER) {
        if (req->player == self->statePlayer) {
            if (req->code == SEEK_MARKER_LOSE_LIFE) {
                LoseLife();
            }
        }
    }
}
