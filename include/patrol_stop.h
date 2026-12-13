// SPDX-License-Identifier: CC0-1.0
// Role: a guard's patrol stop: OFF/READY/ON (0/1/2); ON plays its animation on the guard and turns its keyed walker targets on; an animation-less ON stop times out (UpdatePatrolStopGroup).
// Class 0x62 (descriptor g_patrolStopClass, 0x330 bytes), a placed object that watches for one object
// id. Written for this project from what retail's code does (matching/config/us/classes.tsv).
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its retail offset.
#ifndef PATROL_STOP_H
#define PATROL_STOP_H

#include "placed_object.h"
#include "walker_target_entry.h"
struct PatrolStopGroup; // patrol_stop.h

// 0x62: a patrol stop: an object a guard's patrol clip names in an object-callback event, where the
// guard stops to play this object's animation (AGENT_STATE_PATROL_ACTION; HandleAgentNotification).
// InitPatrolStop sets state and groupId to -1 (none); HandlePatrolStopNotification resets the
// object when a player of its animation reaches its end.
struct PatrolStop : PlacedObject {
    s32 state;              // 0x2D0: -1 for none
    f32 stateTime;          // 0x2D4: the game time its state last changed
    f32 stateDuration;      // 0x2D8: how long state 2 lasts (UpdatePatrolStopGroup)
    Animation* animation;   // 0x2DC: the object with id 0x2EB, found at start (g_patrolStopLinks);
                            // an agent plays it (PlayAgentPatrolStopAnimation); an ON item with one does not
                            // time out (UpdatePatrolStopGroup)
    s32 groupId;            // 0x2E0: -1 for none
    s32 targetCount;        // 0x2E4
    WalkerTargetEntry targets[4]; // 0x2E8: the keyed walker targets
    PatrolStopGroup* group; // 0x328: the record of the ones sharing groupId (GroupGuardSquadPatrolStops), whose timeouts an agent schedules
    u8 pad32C[0x330 - 0x32C];
};

typedef char check_PatrolStop[sizeof(PatrolStop) == 0x330 ? 1 : -1];

struct GuardSquad;          // include/guard_squad.h

// The 48-byte record of the class 0x62 objects that share an id (PatrolStop::group): CreatePatrolStopGroup
// makes it, AddPatrolStopToGroup and RemovePatrolStopFromGroup keep its objects, QueuePatrolStopGroupUpdate
// queues UpdatePatrolStopGroup on it.
struct PatrolStopGroup {
    void** methods;         // 0x00: g_patrolStopGroupMethods, a table of six zero words (CreatePatrolStopGroup); no code reads the field or the table
    s32 count;              // 0x04
    PatrolStop* items[8]; // 0x08
    s32 scheduled;          // 0x28: UpdatePatrolStopGroup is queued
    GuardSquad* owner;      // 0x2C: the keeper that made it (GroupGuardSquadPatrolStops)
};

typedef char check_PatrolStopGroup[sizeof(PatrolStopGroup) == 0x30 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitPatrolStop(PatrolStop* self);                       // class 0x62's init method
void HandlePatrolStopNotification(PatrolStop* self, s32 kind, BaseObject* msg); // class 0x62's notification handler
void StartPatrolStop(PatrolStop* self);                      // class 0x62's start method
void UpdatePatrolStop(void);                                       // class 0x62's update method (empty)

#endif
