// SPDX-License-Identifier: CC0-1.0
// Class 0x89 (descriptor g_guardSquadClass, 0x190 bytes), the squad: a group of guards that share one
// alert (GuardSquadState, agent_state.h). When one of them sees Sly the whole squad is alerted;
// when none does any more they search where he was last seen, then calm down. Written for this
// project from what retail's code does (matching/config/us/classes.tsv).
//
// The fields follow the parent's and end at the size the descriptor gives; the pads keep
// every field at its retail offset. Fields are named for what the code does with them.
#ifndef GUARD_SQUAD_H
#define GUARD_SQUAD_H

#include "base_object.h"
#include "placed_object.h"

struct Alarm;
struct Agent;     // its guards (switched_collider.h); each keeps it at Agent::squad

// A group of up to sixteen objects: the ones found so far, then the ids still to find
// (ResolveGuardSquadIds looks each one up and adds what it finds).
struct GuardGroup {
    s32 count;              // 0x00
    Agent* found[16];       // 0x04
    s32 wantedCount;        // 0x44
    s32 wanted[16];         // 0x48: their ids
};

struct GuardSquad : BaseObject {
    u8 pad34[0x40 - 0x34];
    Vec4 lastSeenTargetPos; // 0x40: where a member last saw the target (DoesAnyGuardSquadMemberSeeTarget)
    s32 state;              // 0x50: its GuardSquadState (ChooseGuardSquadState picks the next)
    f32 stateSince;         // 0x54: the game time it was set (SetGuardSquadState)
    GuardGroup members;     // 0x58: its guards (their squad is set to it)
    GuardGroup searchSpots; // 0xE0: objects whose positions and headings are its search spots
    s32 alarmCount;         // 0x168: the alarms at 0x16C (AddGuardSquadAlarm adds one once)
    Alarm* alarms[4]; // 0x16C: the alarms of its guards (ResolveAlarmObjects, AddAgentAlarm); alerted sets them sounding, calm idle, empty disabled (SetGuardSquadAlarmStates)
    s32 queued;             // 0x17C: an update is queued (QueueGuardSquadUpdate; UpdateGuardSquad clears it)
    s32 waitingStopGroupId; // 0x180: the groupId of the patrol stops that go READY and wait for their group: set by the first member to reach a stop with a groupId (HandleAgentNotification), -1 again once UpdatePatrolStopGroup finds every stop of that group READY and turns them ON
    SoundLevelEntry* alertSoundLevel; // 0x184: the sound level 0x6B pushed while alerted [inference: the alert music]
    s32 targetSeen;         // 0x188: whether a member sees the target (UpdateGuardSquad)
    u8 pad18C[0x190 - 0x18C];
};

typedef char check_GuardGroup[sizeof(GuardGroup) == 0x88 ? 1 : -1];
typedef char check_GuardSquad[sizeof(GuardSquad) == 0x190 ? 1 : -1];

void InitGuardSquad(GuardSquad* self);          // class 0x89's init method
void ResolveGuardSquadIds(GuardSquad* self);    // class 0x89's post-load method

#endif
