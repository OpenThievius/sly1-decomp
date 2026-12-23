// SPDX-License-Identifier: CC0-1.0
// The alarms (alarm.h) and the boxes that disable them when broken.
#include "common.h"
#include "class_id.h"
#include "player_state.h"
#include "list_walk.h"
#include "alarm.h"
#include "security_device.h"
#include "breakable.h"
#include "pose_source.h"
#include "object_finder.h"
#include "functions/agent.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/object_finder.h"
#include "functions/signal_repeater.h"
#include "functions/game_progress.h"
#include "functions/player.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/switch.h"
#include "functions/breakable.h"
#include "queued_call.h"
#include "base_object.h"
#include "functions/object_properties.h"
#include "functions/world.h"
#include "functions/game_clock.h"
#include "functions/placed_object.h"
#include "functions/alarm.h"
#include "functions/object_class.h"
#include "state_graph.h"
#include "level_data_ids.h"
#include "sound_level.h"
#include "sound_effect_id.h"

// The breakOpen method of an alarm box: unless it is already broken, tells its alarm that one more box is
// broken, then breaks open like any breakable.
void BreakAlarmBox(AlarmBox* object)
{
    if (!object->broken) {
        CountBrokenAlarmBox(object->alarm);
    }
    BreakOpen(object);
}

// Sets the alarm an alarm box belongs to.
void SetAlarmBoxAlarm(AlarmBox* object, Alarm* alarm)
{
    object->alarm = alarm;
}

// Sets an alarm up with no state yet (-1) and its own bit of the flag table, which remembers that
// it was disabled.
void InitAlarm(Alarm* self)
{
    InitCollider(self);
    self->state = -1;
    self->flagIndex = TakeFlagTableIndex(&g_flagTable);
}

// Starts an alarm: its objects are found once every object is started (ResolveAlarmObjects), and
// its child state graph gets a walker, which shows the alarm's state.
void StartAlarm(Alarm* self)
{
    ListFrame it;
    AppendQueuedCall(self->world, (QueuedCallFn)ResolveAlarmObjects, self, 0, 0);
    StartPlacedObject(self);
    BeginListWalk(&it, &self->children);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&it))) {
        if (IsObjectOfKind(child, CLASS_STATE_GRAPH) && !self->stateGraph) {
            self->stateGraph = (StateGraph*)child;
        }
    }
    if (self->stateGraph) {
        self->walker = CreateStateWalker(self->stateGraph, self, -1, ANIMATION_PLAYER_FOLLOW_CURVES);
        StartAndDetachObject(self->stateGraph);
    }
    EndListWalk(&it);
}

// Copies an alarm, but each keeps its own bit of the flag table.
void CopyAlarm(Alarm* self, Alarm* src)
{
    s32 flagIndex = self->flagIndex;
    CopyCollider(self, src);
    self->flagIndex = flagIndex;
}

// Updates an alarm each frame. A sounding alarm with a reset delay goes back to idle once it has
// passed. Once every alarm box is broken the alarm is disabled for good. While it sounds and Sly is
// in a key scene (collecting a treasure key or unlocking a key door), every alarm box breaks, which
// disables it.
void UpdateAlarm(Alarm* self, f32 dt)
{
    UpdateCollider(self, dt);
    if (self->state == ALARM_STATE_SOUNDING && self->resetDelay != 0.0f
        && self->resetDelay < g_gameClock.time - self->stateTime) {
        SetAlarmState(self, ALARM_STATE_IDLE);
        return;
    }
    if (self->alarmBoxIdCount > 0 && self->brokenBoxCount == self->alarmBoxIdCount) {
        SetAlarmState(self, ALARM_STATE_DISABLED);
        return;
    }
    if (self->state != ALARM_STATE_SOUNDING || g_player->state != PLAYER_STATE_KEY_SCENE) {
        return;
    }
    for (s32 i = 0; i < self->alarmBoxIdCount; i++) {
        BaseObject* found = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED,
                                                self->alarmBoxIds[i], self);
        if (found && IsObjectOfKind(found, CLASS_ALARM_BOX)) {
            AlarmBox* alarmBox = (AlarmBox*)found;
            alarmBox->descriptor()->breakOpen(alarmBox);
        }
    }
}

// Finds the objects of the alarm's three id lists: its alarm boxes and security devices, each told
// its alarm, and the guards whose squads set it off. An alarm that was disabled before starts
// disabled.
// Bug: the ids of boxes that are not found stay in the list while the count drops, so UpdateAlarm misses the last ones.
void ResolveAlarmObjects(Alarm* self)
{
    s32 kept = 0;
    s32 i;
    for (i = 0; i < self->alarmBoxIdCount; i++) {
        BaseObject* found = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED,
                                                self->alarmBoxIds[i], self);
        if (found && IsObjectOfKind(found, CLASS_ALARM_BOX)) {
            SetAlarmBoxAlarm((AlarmBox*)found, self);
            kept++;
        }
    }
    self->alarmBoxIdCount = kept;
    for (i = 0; i < self->deviceIdCount; i++) {
        BaseObject* found = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED,
                                                self->deviceIds[i], self);
        if (found && IsObjectOfKind(found, CLASS_SECURITY_DEVICE)) {
            SecurityDevice* device = (SecurityDevice*)found;
            self->devices[self->deviceCount++] = device;
            device->descriptor()->setAlarm(device, self);
        }
    }
    for (i = 0; i < self->guardIdCount; i++) {
        BaseObject* found = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED,
                                                self->guardIds[i], self);
        if (found && IsObjectOfKind(found, CLASS_AGENT)) {
            AddAgentAlarm((Agent*)found, self);
        }
    }
    if (TestFlagTableBit(&g_flagTable, self->flagIndex)) {
        SetAlarmState(self, ALARM_STATE_DISABLED);
    } else {
        SetAlarmState(self, ALARM_STATE_IDLE);
    }
}

// Switches the alarm to a new state. Leaving the sounding state stops the siren, its sound level
// and its walker targets. Each state then sends the state graph's walker to its own node and tells
// the devices: idle sets them back to idle mode, disabled shuts them down, sounding switches them
// to alarm mode. The Master Thief Sprint's countdown runs at 2 to the power of
// g_sprintSpeedUpCounter's count, so an alarm that starts sounding doubles its speed, until it is
// disabled while it still sounds.
void SetAlarmState(Alarm* self, s32 state)
{
    if (self->state == state) {
        return;
    }
    // Leaving the sounding state: the siren, the sound level and the walker targets end
    switch (self->state) {
    case ALARM_STATE_IDLE:
    case ALARM_STATE_DISABLED:
        break;
    case ALARM_STATE_SOUNDING:
        EndPlayingSound(self->siren, 0);
        ReleaseSoundLevel(self->alertSoundLevel);
        SendWalkersToTargets(self->world, self->walkerTargetCount, self->walkerTargets, self, 0);
        if (state == ALARM_STATE_DISABLED) {
            DecrementCounter(&g_sprintSpeedUpCounter);
        }
        break;
    }
    self->state = state;
    self->stateTime = g_gameClock.time;
    switch (state) {
    case ALARM_STATE_IDLE:
        if (self->walker) {
            SetStateWalkerTarget(self->walker, ALARM_GRAPH_IDLE);
        }
        ResetAlarmDevices(self);
        break;
    case ALARM_STATE_DISABLED:
        // The walker jumps to its node; the script hears whether it was disabled before
        if (self->walker) {
            TeleportStateWalker(self->walker, ALARM_GRAPH_DISABLED);
        }
        ShutDownAlarmDevices(self);
        if (TestFlagTableBit(&g_flagTable, self->flagIndex)) {
            TriggerScriptEvent(self, SCRIPT_EVENT_RESTORED, 0, NULL);
        } else {
            TriggerScriptEvent(self, SCRIPT_EVENT_DEACTIVATED, 0, NULL);
        }
        SetFlagTableBit(&g_flagTable, self->flagIndex);
        break;
    case ALARM_STATE_SOUNDING:
        if (self->walker) {
            SetStateWalkerTarget(self->walker, ALARM_GRAPH_SOUNDING);
        }
        if (!self->silent) {
            StartSoundEffect(SOUND_EFFECT_ALARM_SIREN, &self->siren, self, NULL, 8000.0f, 5000.0f, 1.0f, 0.0f, 0.0f, NULL,
                             NULL);
        }
        self->alertSoundLevel = PushSoundLevel(SOUND_LEVEL_MAX);
        SwitchAlarmDevicesToAlarm(self);
        SendWalkersToTargets(self->world, self->walkerTargetCount, self->walkerTargets, self, 1);
        TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
        IncrementCounter(&g_sprintSpeedUpCounter);
        break;
    }
}

// Sets the alarm's state from an AlarmMessage.
void SetAlarmStateFromMessage(Alarm* self, s32 message)
{
    s32 state;
    switch (message) {
    case ALARM_MESSAGE_SOUND:
        state = ALARM_STATE_SOUNDING;
        break;
    case ALARM_MESSAGE_SILENCE:
        state = ALARM_STATE_IDLE;
        break;
    case ALARM_MESSAGE_DISABLE:
        state = ALARM_STATE_DISABLED;
        break;
    default:
        return;
    }
    SetAlarmState(self, state);
}

// Counts one more of the alarm's boxes broken.
void CountBrokenAlarmBox(Alarm* self)
{
    self->brokenBoxCount++;
}

// Going idle: sets back to idle mode each device that has no initial state of its own.
void ResetAlarmDevices(Alarm* self)
{
    for (s32 i = 0; i < self->deviceCount; i++) {
        SecurityDevice* device = self->devices[i];
        if (device->initialState == -1 && device->descriptor()->setAlarmMode) {
            device->descriptor()->setAlarmMode(device, SECURITY_ALARM_MODE_IDLE);
        }
    }
}

// Disabled: shuts each device down.
void ShutDownAlarmDevices(Alarm* self)
{
    for (s32 i = 0; i < self->deviceCount; i++) {
        SecurityDevice* device = self->devices[i];
        if (device->descriptor()->shutDown) {
            device->descriptor()->shutDown(device);
        }
    }
}

// Sounding: switches each device to alarm mode.
void SwitchAlarmDevicesToAlarm(Alarm* self)
{
    for (s32 i = 0; i < self->deviceCount; i++) {
        SecurityDevice* device = self->devices[i];
        if (device->descriptor()->switchToAlarm) {
            device->descriptor()->switchToAlarm(device);
        }
    }
}

// Adds the id of an alarm box, while there is room.
void AddAlarmBoxId(Alarm* self, s32 id)
{
    if ((u32)self->alarmBoxIdCount < ALARM_BOX_ID_CAPACITY) {
        self->alarmBoxIds[self->alarmBoxIdCount++] = id;
    }
}

// Adds the id of a security device, while there is room.
void AddAlarmDeviceId(Alarm* self, s32 id)
{
    if ((u32)self->deviceIdCount < ALARM_DEVICE_CAPACITY) {
        self->deviceIds[self->deviceIdCount++] = id;
    }
}

// Adds the id of a guard whose squad sets the alarm's state, while there is room.
void AddAlarmGuardId(Alarm* self, s32 id)
{
    if ((u32)self->guardIdCount < ALARM_GUARD_ID_CAPACITY) {
        self->guardIds[self->guardIdCount++] = id;
    }
}

// Adds or updates a walker target: when the alarm starts sounding (onState set) or stops (clear),
// the state walker of the object of the id goes to state. key picks one of an object's walkers by
// its graph's id, -1 for any.
void AddAlarmWalkerTarget(Alarm* self, s32 onState, s32 id, s32 key, s32 state)
{
    SetWalkerTarget(self->walkerTargets, ALARM_WALKER_TARGET_CAPACITY, &self->walkerTargetCount, onState, id, key, state);
}

// Lists the alarm's devices for a script; false once the list refuses one.
s32 ListAlarmDevices(Alarm* self, ScriptListBuilder* list)
{
    for (s32 i = 0; i < self->deviceCount; i++) {
        if (!AppendValueToScriptList(list, &self->devices[i])) {
            return 0;
        }
    }
    return 1;
}
