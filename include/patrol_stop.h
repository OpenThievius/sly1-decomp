// SPDX-License-Identifier: CC0-1.0
// Role: a guard's patrol stop: PATROL_STOP_OFF, READY or ON; ON plays its animation on the guard
// and turns its keyed walker targets on; an animation-less ON stop times out
// (UpdatePatrolStopGroup). CLASS_PATROL_STOP (descriptor g_patrolStopClass, 0x330 bytes), a placed
// object that watches for one object id.
//
// Its fields follow PlacedObject's and end at the size its descriptor gives; the pads keep every
// field at its offset.
#ifndef PATROL_STOP_H
#define PATROL_STOP_H

#include "placed_object.h"
#include "walker_target_entry.h"
struct PatrolStopGroup; // patrol_stop.h

// The states of a patrol stop (PatrolStop::state; -1 before it starts).
enum PatrolStopState {
    PATROL_STOP_OFF = 0,    // waiting for a guard; its walker targets are off
    PATROL_STOP_READY = 1,  // reached, in its squad's waiting group (GuardSquad::waitingStopGroupId): waits until every stop of its group is READY
    PATROL_STOP_ON = 2,     // acting: its guard plays its animation and its walker targets are on, until it times out (no animation) or its guard hands it back (LeaveAgentState)
};

// The keyed walker targets a patrol stop holds (PatrolStop::targets).
#define PATROL_STOP_TARGET_CAPACITY 4

// 0x62: a patrol stop: an object a guard's patrol clip names in an object-callback event, where the
// guard stops to play this object's animation (AGENT_STATE_PATROL_ACTION; HandleAgentNotification).
// InitPatrolStop sets state and groupId to -1 (none); HandlePatrolStopNotification resets the
// object when a player of its animation reaches its end.
struct PatrolStop : PlacedObject {
    s32 state;              // a PatrolStopState, -1 for none
    f32 stateTime;          // the game time its state last changed
    f32 stateDuration;      // how long PATROL_STOP_ON lasts (UpdatePatrolStopGroup)
    Animation* animation;   // the object with id 0x2EB, found at start (g_patrolStopLinks);
                            // an agent plays it (PlayAgentPatrolStopAnimation); an ON item with one does not
                            // time out (UpdatePatrolStopGroup)
    s32 groupId;            // -1 for none
    s32 targetCount;
    WalkerTargetEntry targets[PATROL_STOP_TARGET_CAPACITY]; // the keyed walker targets
    PatrolStopGroup* group; // the record of the ones sharing groupId (GroupGuardSquadPatrolStops), whose timeouts an agent schedules
    u8 reserved[4];
};

typedef char check_PatrolStop[sizeof(PatrolStop) == 0x330 ? 1 : -1];

struct GuardSquad;          // include/guard_squad.h

// The patrol stops a group holds (PatrolStopGroup::items).
#define PATROL_STOP_GROUP_CAPACITY 8

// The 48-byte record of the CLASS_PATROL_STOP objects that share an id (PatrolStop::group):
// CreatePatrolStopGroup makes it, AddPatrolStopToGroup and RemovePatrolStopFromGroup keep its
// objects, QueuePatrolStopGroupUpdate queues UpdatePatrolStopGroup on it.
struct PatrolStopGroup {
    void** methods;         // g_patrolStopGroupMethods, a table of six zero words (CreatePatrolStopGroup); no code reads the field or the table
    s32 count;
    PatrolStop* items[PATROL_STOP_GROUP_CAPACITY];
    s32 scheduled;          // UpdatePatrolStopGroup is queued
    GuardSquad* owner;      // the keeper that made it (GroupGuardSquadPatrolStops)
};

typedef char check_PatrolStopGroup[sizeof(PatrolStopGroup) == 0x30 ? 1 : -1];

#endif
