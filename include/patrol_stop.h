// SPDX-License-Identifier: CC0-1.0
// The patrol stop, a place on a guard's patrol where it does something. The guard's patrol clip names the stop in an
// object event; the guard then plays the stop's animation, or stays there for a while without one
// (AGENT_STATE_PATROL_ACTION), and goes on with its patrol after that (but see HandleAgentNotification).
#ifndef PATROL_STOP_H
#define PATROL_STOP_H

#include "object_link.h"
#include "placed_object.h"
#include "walker_target.h"

struct GuardSquad;      // guard_squad.h
struct PatrolStopGroup;

// PatrolStop::state.
enum PatrolStopState {
    PATROL_STOP_NONE = -1,  // before it starts
    PATROL_STOP_OFF = 0,    // no guard is at it
    PATROL_STOP_READY = 1,  // its guard waits for those of the other stops of the group
    PATROL_STOP_ON = 2,     // its guard is acting
};

#define PATROL_STOP_TARGET_CAPACITY 4

struct PatrolStop : PlacedObject {
    s32 state;              // a PatrolStopState
    f32 stateTime;          // the clock when the state last changed
    f32 stateDuration;      // how long the guard stays at a stop without an animation, in seconds
    Animation* animation;   // what the guard does there, or null
    s32 groupId;            // the stops at which guards wait for each other share one; OBJECT_ID_NONE for none
    s32 targetCount;
    WalkerTarget targets[PATROL_STOP_TARGET_CAPACITY]; // the state walkers it moves as it goes on and off
    PatrolStopGroup* group;
    u8 reserved[4];
};

typedef char check_PatrolStop[sizeof(PatrolStop) == 0x330 ? 1 : -1];

// The objects a patrol stop finds when it starts, and unused space.
struct PatrolStopLinks {
    ObjectLink links[1];
#ifdef VERSION_EU
    u8 unused[372];
#else
    u8 unused[356];
#endif
};

#define PATROL_STOP_GROUP_CAPACITY 8

// The stops with one groupId, or a single stop without one.
struct PatrolStopGroup {
    void** methods;         // g_patrolStopGroupMethods; unused
    s32 count;
    PatrolStop* stops[PATROL_STOP_GROUP_CAPACITY];
    s32 updateQueued;       // an update is queued for this frame
    GuardSquad* owner;      // the squad whose guards wait for each other; the stops of a cone guard have none
};

typedef char check_PatrolStopGroup[sizeof(PatrolStopGroup) == 0x30 ? 1 : -1];

#endif
