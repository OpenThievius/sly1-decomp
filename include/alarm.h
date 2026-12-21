// SPDX-License-Identifier: CC0-1.0
// Alarm (descriptor g_alarmClass, 0x6C0 bytes), the alarm: idle, sounding or disabled. It keeps
// three lists of object ids: its alarm boxes (AlarmBox, AlarmBox in masked_collider.h), breakable
// objects that disable it for good once all are broken; its security devices (SecurityDevice,
// security_device.h: lasers, searchlights, floor sensors), any of which sets it sounding when
// tripped and which it switches to alarm mode when it sounds (and, for those whose initialState is
// -1, arms in idle mode when it goes idle); and guards (class 8), whose squad sets it sounding
// while alerted, idle once calm and disabled once empty (SetGuardSquadAlarmStates). While sounding
// it plays the siren (sound 0x15) and the alert sound level 0x6B, sends its walker targets to their
// on states, and falls back to idle after resetDelay.
#ifndef ALARM_H
#define ALARM_H

#include "collider.h"
#include "walker_target_entry.h"
struct ScriptListBuilder; // script_list.h
struct StateGraph;      // state_graph.h

struct SecurityDevice;     // security_device.h
struct PlayingSound;
struct SoundLevelEntry;
struct StateWalker;     // a handle CreateStateWalker makes (state_walker.h)

// The states of an alarm (Alarm::state; -1 before its first).
enum AlarmState {
    ALARM_STATE_IDLE = 0,       // its devices in idle mode
    ALARM_STATE_DISABLED = 1,   // off for good (its alarm boxes broken, or its guards gone), its flag-table bit set
    ALARM_STATE_SOUNDING = 2,   // the siren on, its devices in alarm mode
};

// The modes SetAlarmStateFromMessage takes from a tripped device, a guard squad or a script.
enum AlarmMessage {
    ALARM_MESSAGE_SOUND = 0,    // to ALARM_STATE_SOUNDING
    ALARM_MESSAGE_SILENCE = 1,  // to ALARM_STATE_IDLE
    ALARM_MESSAGE_DISABLE = 2,  // to ALARM_STATE_DISABLED
};

// How many ids, devices, guards and walker targets an alarm has room for (Alarm::alarmBoxIds,
// deviceIds and devices, guardIds, walkerTargets).
#define ALARM_BOX_ID_CAPACITY 4
#define ALARM_DEVICE_CAPACITY 16
#define ALARM_GUARD_ID_CAPACITY 6
#define ALARM_WALKER_TARGET_CAPACITY 8

struct Alarm : Collider {
    s32 state;              // an AlarmState, set by SetAlarmState (-1 at set-up)
    f32 stateTime;          // the clock when the state changed (g_gameTime)
    StateGraph* stateGraph; // the first child of kind 0x88 (StartAlarm), whose walker goes to the state's node
    StateWalker* walker;    // a handle CreateStateWalker makes for stateGraph
    f32 resetDelay;         // how long it sounds before it falls back to idle; 0, until something silences it
    s32 alarmBoxIdCount;    // the ids at alarmBoxIds; after ResolveAlarmObjects, the alarm boxes found
    s32 alarmBoxIds[ALARM_BOX_ID_CAPACITY]; // AddAlarmBoxId appends
    s32 deviceIdCount;
    s32 deviceIds[ALARM_DEVICE_CAPACITY]; // AddAlarmDeviceId appends; objects of kind 0x30 are put in devices
    s32 deviceCount;
    SecurityDevice* devices[ALARM_DEVICE_CAPACITY]; // the security devices found (kind 0x30); the state changes tell them
    s32 guardIdCount;
    s32 guardIds[ALARM_GUARD_ID_CAPACITY]; // AddAlarmGuardId appends; objects of kind 8 are told AddAgentAlarm
    s32 brokenBoxCount;     // counted up by CountBrokenAlarmBox; the alarm is disabled when it equals alarmBoxIdCount
    PlayingSound* siren;    // the siren (sound 0x15), stopped when it stops sounding
    SoundLevelEntry* soundLevel; // the sound level 0x6B pushed while sounding [inference: the alert music, as GuardSquad::alertSoundLevel]
    s32 silent;             // set, sounding does not start the siren
    s32 walkerTargetCount;  // the entries of walkerTargets (UpsertKeyedEntry)
    WalkerTargetEntry walkerTargets[ALARM_WALKER_TARGET_CAPACITY]; // up to 8 objects' state walkers and the states they go to when it starts and stops sounding (AddAlarmWalkerTarget, SetGatheredWalkerTargets)
    s32 flagIndex;          // its bit of the table at g_flagTable, set once disabled (TakeFlagTableIndex)
    u8 reserved[12];
};

typedef char check_Alarm[sizeof(Alarm) == 0x6C0 ? 1 : -1];

#endif
