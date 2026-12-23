// SPDX-License-Identifier: CC0-1.0
// The patrol stop, a place on a guard's patrol where it does something, and the groups of stops whose guards
// wait for each other.
#include "common.h"
#include "base_object.h"
#include "controllable.h"
#include "game_clock.h"
#include "patrol_stop.h"
#include "guard_squad.h"
#include "pose_source.h"
#include "object_message.h"
#include "object_link.h"
#include "level_data_ids.h"
#include "object_finder.h"
#include "functions/heap.h"
#include "functions/switch.h"
#include "functions/placed_object.h"
#include "functions/world.h"
#include "functions/patrol_stop.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_move.h"

PatrolStopLinks g_patrolStopLinks = {
    { { OBJECT_LINK_OPTIONAL, PATROL_STOP_CLIP, offsetof(PatrolStop, animation) } }
};

void InitPatrolStop(PatrolStop* self)
{
    InitPlacedObject(self);
    self->state = PATROL_STOP_NONE;
    self->groupId = OBJECT_ID_NONE;
}

void StartPatrolStop(PatrolStop* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_patrolStopLinks.links), g_patrolStopLinks.links);
    SetPatrolStopState(self, PATROL_STOP_OFF);
    self->desc->removeFromParent(self);
}

// Adds a state walker that the stop sends to a state when it comes on (isOn) or goes off.
s32 AddPatrolStopWalkerTarget(PatrolStop* self, s32 isOn, s32 id, s32 key, s32 state)
{
    return SetWalkerTarget(self->targets, PATROL_STOP_TARGET_CAPACITY, &self->targetCount, isOn, id, key, state);
}

void UpdatePatrolStop(PatrolStop* self, f32 dt)
{
}

// Changes the stop's state, moves its walker targets and tells those who listen to it.
void SetPatrolStopState(PatrolStop* self, s32 state)
{
    if (self->state != state) {
        if (state != PATROL_STOP_OFF) {
            if (state == PATROL_STOP_ON) {
                SendWalkersToTargets(g_currentWorld, self->targetCount, self->targets, self, 1);
            }
        } else if (self->state == PATROL_STOP_ON) {
            SendWalkersToTargets(g_currentWorld, self->targetCount, self->targets, self, 0);
        }
        ObjectNotice change;
        change.oldState = self->state;
        change.stop = self;
        change.state = state;
        self->state = state;
        self->stateTime = g_gameClock.time;
        self->desc->sendNotification(self, OBJECT_NOTIFY_STATE_CHANGED, &change);
    }
}

void HandlePatrolStopNotification(PatrolStop* self, s32 kind, void* arg)
{
    HandlePlacedObjectNotification(self, kind, arg);
    if (kind == OBJECT_NOTIFY_ANIMATION_ENDED && ((AnimationPlayer*)arg)->anim == self->animation) {
        SetPatrolStopState(self, PATROL_STOP_OFF);
    }
}

PatrolStopGroup* CreatePatrolStopGroup(void)
{
    PatrolStopGroup* group = (PatrolStopGroup*)AllocateZeroedFrontMemory(sizeof(PatrolStopGroup));
    group->methods = g_patrolStopGroupMethods;
    return group;
}

void AddPatrolStopToGroup(PatrolStopGroup* self, PatrolStop* stop)
{
    u32 count = self->count;
    if (count < PATROL_STOP_GROUP_CAPACITY) {
        self->stops[count] = stop;
        self->count = count + 1;
    }
}

static inline void MovePatrolStops(PatrolStop** dst, PatrolStop** src, s32 size)
{
    MoveMemory(dst, src, size);
}

void RemovePatrolStopFromGroup(PatrolStopGroup* self, PatrolStop* stop)
{
    s32 i;
    for (i = 0; i < self->count; i++) {
        if (self->stops[i] == stop) {
            break;
        }
    }
    if (i < self->count) {
        MovePatrolStops(&self->stops[i], &self->stops[i + 1], (self->count - i) * sizeof(PatrolStop*) - sizeof(PatrolStop*));
        self->count--;
    }
}

// For the group its squad waits for, starts all the stops once a guard has reached every one of them. For any
// other group, ends the stops that have lasted their time; one with an animation ends when that does.
void UpdatePatrolStopGroup(PatrolStopGroup* self)
{
    self->updateQueued = 0;
    if (self->owner && self->owner->waitingStopGroupId != OBJECT_ID_NONE
        && self->stops[0]->groupId == self->owner->waitingStopGroupId) {
        s32 i;
        for (i = 0; i < self->count; i++) {
            if (self->stops[i]->state != PATROL_STOP_READY) {
                break;
            }
        }
        if (i >= self->count) {
            for (i = 0; i < self->count; i++) {
                SetPatrolStopState(self->stops[i], PATROL_STOP_ON);
            }
            self->owner->waitingStopGroupId = OBJECT_ID_NONE;
        }
        return;
    }
    for (s32 i = 0; i < self->count; i++) {
        PatrolStop* stop = self->stops[i];
        if (stop->state != PATROL_STOP_ON) {
            continue;
        }
        if (stop->animation) {
            continue;
        }
        f32 timeOn = g_gameClock.time - stop->stateTime;
        if (stop->stateDuration < timeOn) {
            SetPatrolStopState(stop, PATROL_STOP_OFF);
        }
    }
}

// Has the group updated once this frame, however many of its guards ask.
void QueuePatrolStopGroupUpdate(PatrolStopGroup* self)
{
    if (self->updateQueued == 0) {
        self->updateQueued = 1;
        AppendQueuedCall(g_currentWorld, (QueuedCallFn)UpdatePatrolStopGroup, self, -1, 0);
    }
}
