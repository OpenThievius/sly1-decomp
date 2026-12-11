// SPDX-License-Identifier: CC0-1.0
// The file from 0x1EF838 to 0x1EFCE8 (its .data from 0x275E10, g_patrolStopLinks): a guard's patrol
// stop (class 0x62, include/patrol_stop.h) and the groups that update them. The range 0x1E88D0 to
// 0x1F2758 has one static initializer, warp_menu.cpp's at its end, and retail shows no padding or
// other file edge inside it, so it could have been one file; it is cut by role, and each cut is a
// choice (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a file"). Its start could lie from
// 0x1EE5C8 to 0x1EF868 (vif_writer.cpp says why). Its data is read only by StartPatrolStop, which
// ends at 0x1EF8C0, and the screen fade's (g_screenFade) from 0x1EFEE0, so its end could lie from
// 0x1EF8C0 to 0x1EFEE0; it is where the patrol stops' functions end. PAL's label runs 16 zero bytes
// longer (PATROL_STOP_LINKS_WORDS). Its name is ours, after the class.
#include "common.h"
#include "asm_functions.h"
#include "globals.h"
#include "game_clock.h"
#include "patrol_stop.h"
#include "guard_squad.h"
#include "attachment.h"
#include "asm_func.h"
#include "functions/heap.h"
#include "functions/zone_collider.h"
#include "functions/placed_object.h"
#include "functions/world.h"
#include "functions/patrol_stop.h"

// The message (kind 0x16) SetPatrolStopState sends with a state change: the old and new states.
struct StateChangeMsg {
    void* self;
    s32 old;
    s32 cur;
};

extern void* g_patrolStopGroupMethods[6];   // global_tables.cpp

// Moves n bytes of the item list down over a removed item.
struct MoveItemsDown {
    static void Of(PatrolStop** dst, PatrolStop** src, s32 n)
    {
        MoveMemory(dst, src, n);
    }
};

// The links StartPatrolStop resolves, one entry; the rest of the label, up to g_screenFade (the
// next file's data), is zero words, 16 bytes more in PAL.
#ifdef VERSION_EU
#define PATROL_STOP_LINKS_WORDS 96
#else
#define PATROL_STOP_LINKS_WORDS 92
#endif
s32 g_patrolStopLinks[PATROL_STOP_LINKS_WORDS] = { 2, 0x2EB, 0x2DC };

// Slot 0 of the patrol stop: base init, and its state and groupId set to -1.
void InitPatrolStop(PatrolStop* self)
{
    InitPlacedObject(self);
    self->state = -1;
    self->groupId = -1;
}

// Slot 16 of the patrol stop: starts the placed object, resolves its link, sets state 0 and
// takes itself out of its parent's list.
void StartPatrolStop(PatrolStop* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 1, (ObjectLink*)g_patrolStopLinks);
    SetPatrolStopState(self, 0);
    self->desc->removeFromParent(self);
}

// Adds or updates a keyed entry in the object's table of 4 (a script built-in calls it).
s32 AddPatrolStopWalkerTarget(PatrolStop* self, s32 isOn, s32 id, s32 key, s32 state)
{
    return UpsertKeyedEntry((ZoneTargetEntry*)self->targets, 4, &self->targetCount, isOn, id, key, state);
}

// Update slot of the patrol stop: does nothing.
void UpdatePatrolStop(PatrolStop* self, f32 dt) {}

// The states of a patrol stop (PatrolStop::state; -1 before it starts).
enum PatrolStopState {
    PATROL_STOP_OFF = 0,    // waiting for a guard; its walker targets are off
    PATROL_STOP_READY = 1,  // reached, in its squad's waiting group (GuardSquad::waitingStopGroupId): waits until every stop of its group is READY
    PATROL_STOP_ON = 2,     // acting: its guard plays its animation and its walker targets are on, until it times out (no animation) or its guard hands it back (LeaveAgentState)
};

// Sets the state of a patrol stop when it changes: entering or leaving ON turns its walker
// targets on or off, and the change is stamped with the game time and sent to the object as a
// STATE_CHANGED notification with the old and new state.
void SetPatrolStopState(PatrolStop* self, s32 state)
{
    if (self->state != state) {
        if (state != PATROL_STOP_OFF) {
            if (state == PATROL_STOP_ON)
                SetGatheredWalkerTargets(g_currentWorld, self->targetCount, (ZoneTargetEntry*)self->targets, self, 1);
        } else {
            if (self->state == PATROL_STOP_ON)
                SetGatheredWalkerTargets(g_currentWorld, self->targetCount, (ZoneTargetEntry*)self->targets, self, 0);
        }
        StateChangeMsg change;
        change.old = self->state;
        change.self = self;
        change.cur = state;
        self->state = state;
        self->stateTime = g_gameClock.time;
        self->desc->sendNotification(self, OBJECT_NOTIFY_STATE_CHANGED, &change);
    }
}

// Slot 13 of the patrol stop: base handling, then a player of its animation reaching its end
// (OBJECT_NOTIFY_ANIMATION_ENDED, whose message is the player) switches it OFF.
void HandlePatrolStopNotification(PatrolStop* self, s32 kind, void* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == OBJECT_NOTIFY_ANIMATION_ENDED) {
        if (((AnimationPlayer*)msg)->anim == self->animation) {
            SetPatrolStopState(self, PATROL_STOP_OFF);
        }
    }
}

// Allocates a zeroed patrol stop group and installs its method table.
void* CreatePatrolStopGroup(void)
{
    PatrolStopGroup* group = (PatrolStopGroup*)AllocateZeroedFrontMemory(sizeof(PatrolStopGroup));
    group->vtbl = g_patrolStopGroupMethods;
    return group;
}

// Appends an object to the group's list while it holds fewer than its 8.
void AddPatrolStopToGroup(PatrolStopGroup* self, PatrolStop* value)
{
    u32 count = self->count;
    if (count < 8) {
        self->items[count] = value;
        self->count = count + 1;
    }
}

// Removes value from the list by moving the following items down one place and lowering the count;
// does nothing when it is not in the list.
void RemovePatrolStopFromGroup(PatrolStopGroup* self, PatrolStop* value)
{
    s32 i;
    for (i = 0; i < self->count; i++) {
        if (self->items[i] == value) break;
    }
    if (i < self->count) {
        MoveItemsDown::Of(&self->items[i], &self->items[i + 1], (self->count - i) * sizeof(PatrolStop*) - sizeof(PatrolStop*));
        self->count--;
    }
}

// Queued by QueuePatrolStopGroupUpdate (each frame a guard spends in AGENT_STATE_PATROL_ACTION). When the
// group is its squad's waiting group (GuardSquad::waitingStopGroupId) it does nothing until every
// stop is READY, then turns them all ON together and clears the waiting group (whether guards ever
// share such a group is not shown: only one-guard squads group their stops); otherwise each ON
// stop without an animation that has been on longer than its duration goes back OFF.
void UpdatePatrolStopGroup(PatrolStopGroup* group)
{
    group->scheduled = 0;
    if (group->owner != 0 && group->owner->waitingStopGroupId != -1 && group->items[0]->groupId == group->owner->waitingStopGroupId) {
        s32 i;
        for (i = 0; i < group->count; i++) {
            if (group->items[i]->state != PATROL_STOP_READY) break;
        }
        if (i >= group->count) {
            for (i = 0; i < group->count; i++) {
                SetPatrolStopState(group->items[i], PATROL_STOP_ON);
            }
            group->owner->waitingStopGroupId = -1;
        }
        return;
    }
    for (s32 i = 0; i < group->count; i++) {
        PatrolStop* item = group->items[i];
        if (item->state != PATROL_STOP_ON) continue;
        if (item->animation != 0) continue;
        f32 timeOn = g_gameClock.time - item->stateTime;
        if (item->stateDuration < timeOn) {
            SetPatrolStopState(item, PATROL_STOP_OFF);
        }
    }
}

// Once per group, queues UpdatePatrolStopGroup on the current world.
void QueuePatrolStopGroupUpdate(PatrolStopGroup* self)
{
    if (self->scheduled == 0) {
        self->scheduled = 1;
        AppendQueuedCall(g_currentWorld, (void*)UpdatePatrolStopGroup, self, -1, 0);
    }
}

LINKER_REMNANT(func_001EFCE0);
