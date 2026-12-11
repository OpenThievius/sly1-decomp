// SPDX-License-Identifier: CC0-1.0
// Class 0x2F (descriptor g_stateTriggerClass, 0x6C0 bytes), the alarm: idle, sounding or disabled.
// It keeps three lists of object ids: its alarm boxes (class 0x22, CountedObject in
// masked_collider.h), breakable objects that disable it for good once all are broken; its
// security devices (class 0x30, timed_object.h: lasers, searchlights, floor sensors), any of
// which sets it sounding when tripped and which it switches to alarm mode when it sounds (and,
// for those whose initialState is -1, arms in idle mode when it goes idle); and
// guards (class 8), whose squad sets it sounding while alerted, idle once calm and disabled once
// empty (SetGuardSquadAlarmStates). While sounding it plays the siren (sound 0x15) and the alert
// sound level 0x6B, sends its walker targets to their on states, and falls back to idle after
// resetDelay. Written for this project from what retail's code does
// (matching/config/us/classes.tsv; src/game/placed_object.cpp).
#ifndef STATE_TRIGGER_H
#define STATE_TRIGGER_H

#include "collider.h"
struct StateGraph;      // state_graph.h

struct TimedObject;     // class 0x30 (timed_object.h)
struct PlayingSound;
struct SoundLevelEntry;
struct StateWalker;     // a handle CreateStateWalker makes (state_walker.h)

// The states of an alarm (StateTrigger::state; -1 before its first).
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

struct StateTrigger : Collider {
    s32 state;              // 0x550: an AlarmState, set by SetAlarmState (-1 at set-up)
    f32 stateTime;          // 0x554: the clock when the state changed (g_gameTime)
    StateGraph* stateGraph; // 0x558: the first child of kind 0x88 (StartAlarm), whose walker goes to the state's node
    StateWalker* walker;    // 0x55C: a handle CreateStateWalker makes for stateGraph
    f32 resetDelay;         // 0x560: how long it sounds before it falls back to idle; 0, until something silences it
    s32 alarmBoxIdCount;    // 0x564: the ids at alarmBoxIds; after ResolveAlarmObjects, the alarm boxes found
    s32 alarmBoxIds[4];     // 0x568: AddAlarmBoxId appends
    s32 deviceIdCount;      // 0x578
    s32 deviceIds[16];      // 0x57C: AddAlarmDeviceId appends; objects of kind 0x30 are put in devices
    s32 deviceCount;        // 0x5BC
    TimedObject* devices[16]; // 0x5C0: the security devices found (kind 0x30); the state changes tell them
    s32 guardIdCount;       // 0x600
    s32 guardIds[6];        // 0x604: AddAlarmGuardId appends; objects of kind 8 are told AddAgentAlarm
    s32 brokenBoxCount;     // 0x61C: counted up by CountBrokenAlarmBox; the alarm is disabled when it equals alarmBoxIdCount
    PlayingSound* siren;    // 0x620: the siren (sound 0x15), stopped when it stops sounding
    SoundLevelEntry* soundLevel; // 0x624: the sound level 0x6B pushed while sounding [inference: the alert music, as GuardSquad::alertSoundLevel]
    s32 silent;             // 0x628: set, sounding does not start the siren
    s32 walkerTargetCount;  // 0x62C: the entries of walkerTargets (UpsertKeyedEntry)
    u8 walkerTargets[0x6B0 - 0x630]; // 0x630: up to 8 objects' state walkers and the states they go to when it starts and stops sounding (AddAlarmWalkerTarget, SetGatheredWalkerTargets)
    s32 flagIndex;          // 0x6B0: its bit of the table at g_flagTable, set once disabled (TakeFlagTableIndex)
    u8 pad6B4[0x6C0 - 0x6B4];
};

typedef char check_StateTrigger[sizeof(StateTrigger) == 0x6C0 ? 1 : -1];

void InitAlarm(StateTrigger* self);                            // slot 0
void CopyAlarm(StateTrigger* self, StateTrigger* src);         // slot 9
void StartAlarm(StateTrigger* self);                           // slot 16
void UpdateAlarm(StateTrigger* self, f32 dt);                  // slot 17
void ResolveAlarmObjects(StateTrigger* self);                  // the callback StartAlarm queues
void SetAlarmState(StateTrigger* self, s32 mode);              // sets the state (an AlarmState)
void SetAlarmStateFromMessage(StateTrigger* self, s32 mode);   // sets the state from an AlarmMessage
void CountBrokenAlarmBox(StateTrigger* self);                  // one more alarm box broken
void ResetAlarmDevices(StateTrigger* self);
void ShutDownAlarmDevices(StateTrigger* self);
void SwitchAlarmDevicesToAlarm(StateTrigger* self);
void AddAlarmBoxId(StateTrigger* self, s32 value);
void AddAlarmDeviceId(StateTrigger* self, s32 value);
void AddAlarmGuardId(StateTrigger* self, s32 value);
s32 ListAlarmDevices(StateTrigger* self, void* arg);

#endif
