// SPDX-License-Identifier: CC0-1.0
// The guard squad, a group of guards that share one alert (GuardSquadState, agent_state.h): when one of
// them sees Sly they all come after him, and when none does any more they search where he was last
// seen, then calm down.
#ifndef GUARD_SQUAD_H
#define GUARD_SQUAD_H

#include "base_object.h"
#include "placed_object.h"

struct Alarm;           // alarm.h
struct Agent;           // agent.h
struct SoundLevelEntry; // sound_level.h

#define GUARD_SQUAD_LIST_CAPACITY 16
#define GUARD_SQUAD_ALARM_CAPACITY 4

// The members, and the ids of those the level names by id (ResolveGuardSquadIds).
struct GuardSquadMembers {
    s32 count;
    Agent* found[GUARD_SQUAD_LIST_CAPACITY];
    s32 idCount;
    s32 ids[GUARD_SQUAD_LIST_CAPACITY];
};

// The objects that mark where the members search and which way they face there.
struct GuardSquadSearchSpots {
    s32 count;
    PlacedObject* found[GUARD_SQUAD_LIST_CAPACITY];
    s32 idCount;
    s32 ids[GUARD_SQUAD_LIST_CAPACITY];
};

struct GuardSquad : BaseObject {
    Vec4 lastSeenTargetPos;
    s32 state;              // a GuardSquadState
    f32 stateTime;          // the clock when the state last changed
    GuardSquadMembers members;
    GuardSquadSearchSpots searchSpots;
    s32 alarmCount;
    Alarm* alarms[GUARD_SQUAD_ALARM_CAPACITY]; // the alarms an alert sets off, silenced when the squad calms down
    s32 updateQueued;       // an update is queued for this frame
    s32 waitingStopGroupId; // the PatrolStop::groupId of the stops at which the members wait for each other, or OBJECT_ID_NONE
    SoundLevelEntry* alertSoundLevel; // the alert music's sound level, held while alerted
    s32 targetSeen;         // whether a member sees the target
};

typedef char check_GuardSquad[sizeof(GuardSquad) == 0x190 ? 1 : -1];

#endif
