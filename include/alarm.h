// SPDX-License-Identifier: CC0-1.0
// Alarm: idle, sounding or disabled. It has three lists of objects: its alarm boxes (AlarmBox,
// breakable.h), which disable it for good once all are broken; its security devices
// (SecurityDevice, security_device.h), any of which sets it sounding when tripped and all of which it
// switches to alarm mode while it sounds; and guards, whose squad sounds it when alerted, silences it
// once calm again and disables it once empty (SetGuardSquadAlarmStates). While sounding it plays its siren and
// the alert music, sends its walker targets to their on states, and goes idle again after resetDelay.
#ifndef ALARM_H
#define ALARM_H

#include "collider.h"
#include "walker_target.h"

struct ScriptListBuilder; // script_list.h
struct StateGraph;        // state_graph.h
struct SecurityDevice;    // security_device.h
struct PlayingSound;
struct SoundLevelEntry;
struct StateWalker;       // state_walker.h

// Alarm::state.
enum AlarmState {
    ALARM_STATE_NONE = -1,      // before the alarm starts
    ALARM_STATE_IDLE = 0,       // its devices in idle mode
    ALARM_STATE_DISABLED = 1,   // off for good (its alarm boxes broken, or its guards gone), its flag-table bit set
    ALARM_STATE_SOUNDING = 2,   // the siren on, its devices in alarm mode
};

// What a tripped device, a guard squad or a script tells the alarm (SetAlarmStateFromMessage).
enum AlarmMessage {
    ALARM_MESSAGE_SOUND = 0,    // to ALARM_STATE_SOUNDING
    ALARM_MESSAGE_SILENCE = 1,  // to ALARM_STATE_IDLE
    ALARM_MESSAGE_DISABLE = 2,  // to ALARM_STATE_DISABLED
};

#define ALARM_BOX_ID_CAPACITY 4
#define ALARM_DEVICE_CAPACITY 16
#define ALARM_GUARD_ID_CAPACITY 6
#define ALARM_WALKER_TARGET_CAPACITY 8

struct Alarm : Collider {
    s32 state;              // an AlarmState (SetAlarmState)
    f32 stateTime;          // the game time when the state changed
    StateGraph* stateGraph; // its first child of that class; the walker goes to the state's node
    StateWalker* walker;
    f32 resetDelay;         // how long it sounds before it goes idle; 0, until something silences it
    s32 alarmBoxIdCount;    // the ids given, then the number of boxes found (ResolveAlarmObjects)
    s32 alarmBoxIds[ALARM_BOX_ID_CAPACITY];
    s32 deviceIdCount;
    s32 deviceIds[ALARM_DEVICE_CAPACITY];
    s32 deviceCount;
    SecurityDevice* devices[ALARM_DEVICE_CAPACITY]; // the devices found for deviceIds
    s32 guardIdCount;
    s32 guardIds[ALARM_GUARD_ID_CAPACITY];
    s32 brokenBoxCount;     // the alarm is disabled when it reaches alarmBoxIdCount
    PlayingSound* siren;
    SoundLevelEntry* alertSoundLevel; // pushed while it sounds: the alert music
    s32 silent;             // set, no siren
    s32 walkerTargetCount;
    WalkerTarget walkerTargets[ALARM_WALKER_TARGET_CAPACITY]; // moved as it starts and stops sounding
    s32 flagIndex;          // its bit of the flag table, set once it is disabled (TakeFlagTableIndex)
    u8 reserved[12];
};

typedef char check_Alarm[sizeof(Alarm) == 0x6C0 ? 1 : -1];

#endif
