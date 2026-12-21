// SPDX-License-Identifier: CC0-1.0
// GuardSquad (descriptor g_guardSquadClass, 0x190 bytes), the squad: a group of guards that share
// one alert (GuardSquadState, agent_state.h). When one of them sees Sly the whole squad is alerted;
// when none does any more they search where he was last seen, then calm down.
//
// The fields follow the parent's and end at the size the descriptor gives; the pads keep
// every field at its offset. Fields are named for what the code does with them.
#ifndef GUARD_SQUAD_H
#define GUARD_SQUAD_H

#include "base_object.h"
#include "placed_object.h"

struct Alarm;
struct Agent;     // its guards (switched_collider.h); each keeps it at Agent::squad

// The most members, member ids, search spots and search spot ids a squad lists.
#define GUARD_SQUAD_LIST_CAPACITY 16
// The most alarms a squad lists (GuardSquad::alarms).
#define GUARD_SQUAD_ALARM_CAPACITY 4

// A group of up to sixteen objects: the ones found so far, then the ids still to find
// (ResolveGuardSquadIds looks each one up and adds what it finds).
struct GuardGroup {
    s32 count;
    Agent* found[GUARD_SQUAD_LIST_CAPACITY];
    s32 wantedCount;
    s32 wanted[GUARD_SQUAD_LIST_CAPACITY]; // their ids
};

struct GuardSquad : BaseObject {
    Vec4 lastSeenTargetPos; // where a member last saw the target (DoesAnyGuardSquadMemberSeeTarget)
    s32 state;              // its GuardSquadState (ChooseGuardSquadState picks the next)
    f32 stateSince;         // the game time it was set (SetGuardSquadState); never read
    GuardGroup members;     // its guards (their squad is set to it)
    GuardGroup searchSpots; // objects whose positions and headings are its search spots
    s32 alarmCount;         // the alarms in alarms (AddGuardSquadAlarm adds one once)
    Alarm* alarms[GUARD_SQUAD_ALARM_CAPACITY]; // the alarms of its guards (ResolveAlarmObjects, AddAgentAlarm); alerted sets them sounding, calm idle, empty disabled (SetGuardSquadAlarmStates)
    s32 queued;             // an update is queued (QueueGuardSquadUpdate; UpdateGuardSquad clears it)
    s32 waitingStopGroupId; // the groupId of the patrol stops that go READY and wait for their group: set by the first member to reach a stop with a groupId (HandleAgentNotification), -1 again once UpdatePatrolStopGroup finds every stop of that group READY and turns them ON
    SoundLevelEntry* alertSoundLevel; // the sound level 0x6B pushed while alerted [inference: the alert music]
    s32 targetSeen;         // whether a member sees the target (UpdateGuardSquad)
};

typedef char check_GuardGroup[sizeof(GuardGroup) == 0x88 ? 1 : -1];
typedef char check_GuardSquad[sizeof(GuardSquad) == 0x190 ? 1 : -1];

#endif
