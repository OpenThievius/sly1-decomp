// SPDX-License-Identifier: CC0-1.0
// The alarm boxes and alarms, the placed object (its set-up, frame, motion, drawing, copying and
// loading, its projector, pose sources, sound and outline pulse), the code checksum, the animations
// with their players and events, the teleport volume and the stream reader.
#include "common.h"
#include "scalar_math.h"
#include "crc32.h"
#include "class_id.h"
#include "player_state.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "list_walk.h"
#include "placed_object.h"
#include "normalize.h"
#include "scaled_quadword.h"
#include "object_event.h"
#include "attack_kind.h"
#include "alarm.h"
#include "security_device.h"
#include "transform_object.h"
#include "state_walker.h"
#include "screen_element.h"
#include "element_stack.h"
#include "breakable.h"
#include "world.h"
#include "animation.h"
#include "pose_source.h"
#include "anim_curve.h"
#include "texture_projector.h"
#include "material.h"
#include "sound_params.h"
#include "screen_fade.h"
#include "object_link.h"
#include "target_binding.h"
#include "camera.h"
#include "bee.h"
#include "crab.h"
#include "script_value.h"
#include "shapes.h"
#include "object_finder.h"
#include "model_part.h"
#include "model_part_request.h"
#include "faded_transform.h"
#include "visibility_area_tree.h"
#include "functions/agent.h"
#include "functions/material.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/disc_access.h"
#include "functions/effect_spawner.h"
#include "functions/player_command_queue.h"
#include "functions/signal_repeater.h"
#include "functions/game_progress.h"
#include "functions/draw_requests.h"
#include "functions/iop_file_client.h"
#include "functions/opening_credits.h"
#include "functions/main_loop.h"
#include "functions/matrix.h"
#include "functions/movie_player.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/placed_object_model.h"
#include "functions/player.h"
#include "functions/climbable.h"
#include "functions/step_sequence.h"
#include "functions/object_list.h"
#include "functions/shadow_caster.h"
#include "functions/texture_projector.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/visibility_area_tree.h"
#include "functions/screen_fade.h"
#include "functions/world_contacts.h"
#include "functions/switch.h"
#include "code_checksum.h"
#include "controllable.h"
#include "teleport_volume.h"
#include "aim_blend_grid.h"
#include "object_message.h"
#include "queued_call.h"
#include "effect_spawner.h"
#include "stream_reader.h"
#include "file_control.h"
#include "disc_file_range.h"
#include "game_progress.h"
#include "base_object.h"
#include "functions/buffered_stream.h"
#include "functions/heap.h"
#include "functions/object_properties.h"
#include "functions/pose_source.h"
#include "functions/script_machine.h"
#include "functions/world.h"
#include "functions/arccosine.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/cdvd.h"
#include "functions/class_descriptors.h"
#include "functions/float_remainder.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_move.h"
#include "functions/memory_set.h"
#include "functions/placed_object.h"
#include "functions/render_frame.h"
#include "functions/screen_element_set.h"
#include "functions/sine.h"
#include "functions/script_value.h"
#include "math_constants.h"
#include "state_graph.h"
#include "link_symbols.h"
#include "disc_sync.h"
#include "libm.h"
#include "level_data_ids.h"
#include "sound_level.h"
#include "unaligned_word.h"

#define ALARM_SIREN_SOUND 0x15              // played while an alarm sounds, unless it is silent
#define ALARM_SOUND_LEVEL SOUND_LEVEL_MAX   // pushed while an alarm sounds, as by an alerted guard squad

// The fade distances: how the level data leaves one unset, and what it is then.
#define FADE_DISTANCE_UNSET F32_MAX
#define DEFAULT_OUTER_FADE_DISTANCE 1.0e10f
#define DEFAULT_INNER_FADE_DISTANCE 2000.0f

#define OUTLINE_ALPHA_FULL 0x80             // a pulsing outline's alpha: 1.0 to the GS

TextureProjector g_defaultProjector;

SpringGains g_defaultPositionSpring = { { 0.0f, 15.0f, 0.015f, 0.0f } };
SpringGains g_defaultVelocitySpring = { { 0.0f, 2.5f, 0.0025f, 0.0f } };
SpringGains g_defaultRotationSpring = { { 0.0f, 15.0f, 1.5f, 0.0f } };
SpringGains g_defaultSpinSpring = { { 0.0f, 2.5f, 0.25f, 0.0f } };
RampProfile g_defaultPositionRamp = { 1500.0f, 0.0f, 0.5f, 4500.0f };
RampProfile g_defaultRotationRamp = { 15.0f, 0.0f, 0.5f, 45.0f };
RampProfile g_fadeRampProfile = { 2.0f, 0.0f, 0.1f, 0.0f };
PaddedQuadratic g_defaultFollowSpeedCurve = { { -50.0f, 4.0f, 0.0f } };
ValueRange g_defaultFollowSpeedLimits = { 0.0f, 400.0f };

// Whether the game's code was found changed (UpdateCodeChecksum); only the first word is used.
s32 g_checksumMismatch[4];

// { preset, high color, low color, period }; the colors are hue, saturation and value
OutlinePulse g_outlinePulsePresets[OUTLINE_PULSE_PRESET_COUNT] = {
    { 0, { 120.0f, 190.0f, 115.0f, 0.0f }, { 120.0f, 190.0f, 60.0f, 0.0f }, 2.0f },
    { 1, { 0.0f, 0.0f, 255.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, 2.0f },
    { 2, { 120.0f, 255.0f, 255.0f, 0.0f }, { 120.0f, 0.0f, 0.0f, 0.0f }, 2.0f },
    { 3, { 240.0f, 255.0f, 255.0f, 0.0f }, { 240.0f, 0.0f, 0.0f, 0.0f }, 2.0f },
    { 4, { 0.0f, 255.0f, 255.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, 2.0f },
    { 5, { 300.0f, 255.0f, 255.0f, 0.0f }, { 300.0f, 0.0f, 0.0f, 0.0f }, 2.0f },
};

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
    s32 previous = self->state;
    if (previous == state) {
        return;
    }
    // Leaving the sounding state: the siren, the sound level and the walker targets end
    switch (previous) {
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
            StartSoundEffect(ALARM_SIREN_SOUND, &self->siren, self, NULL, 8000.0f, 5000.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        }
        self->alertSoundLevel = PushSoundLevel(ALARM_SOUND_LEVEL);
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

// Whether a velocity is too small to move an object: under 2 units a second.
s32 IsVelocityNegligible(const Vec4* velocity)
{
    return Vu0::ToFloat(Vu0::Dot(Vu0::Q(*velocity), Vu0::Q(*velocity))) < 2.0f * 2.0f;
}

// Whether a spin is too small to turn an object: under 0.02 radians a second.
s32 IsSpinNegligible(const Vec4* spin)
{
    return Vu0::ToFloat(Vu0::Dot(Vu0::Q(*spin), Vu0::Q(*spin))) < 0.02f * 0.02f;
}

// Whether an acceleration is too small to matter: under 5 units a second squared.
s32 IsAccelerationNegligible(const Vec4* acceleration)
{
    return Vu0::ToFloat(Vu0::Dot(Vu0::Q(*acceleration), Vu0::Q(*acceleration))) < 5.0f * 5.0f;
}

// Whether an angular acceleration is too small to matter: under 0.05 radians a second squared.
s32 IsSpinAccelerationNegligible(const Vec4* acceleration)
{
    return Vu0::ToFloat(Vu0::Dot(Vu0::Q(*acceleration), Vu0::Q(*acceleration))) < 0.05f * 0.05f;
}

static inline void StoreDefaultRotationMode(PlacedObject* self, s32 mode) { self->defaultRotationMode = mode; }
static inline void CopyMat3(Mat3* dst, const Mat3* src) { *dst = *src; }

// Sets a placed object up: its lists, the culling modes of a root or a child, no fade, every
// visibility bit, the default springs and ramps, and identity rotations.
void InitPlacedObject(PlacedObject* self)
{
    SetListLinkOffset(&self->children, offsetof(BaseObject, next));
    SetListLinkOffset(&self->cluster, offsetof(PlacedObject, clusterLink));
    // A child is culled by its parent; a root culls itself
    if (self->parent) {
        self->visibilityMaskMode = PLACED_VISIBILITY_MASK_KEPT;
        self->areaCullMode = PLACED_AREA_CULL_NONE;
    } else {
        self->visibilityMaskMode = PLACED_VISIBILITY_MASK_QUERIED;
        self->areaCullMode = PLACED_AREA_CULL_WHOLE;
    }
    InitObject(self);
    self->outerFadeDistance = FADE_DISTANCE_UNSET;
    self->visibilityMask = VISIBILITY_ALL_AREAS;
    self->innerFadeDistance = FADE_DISTANCE_UNSET;
    StoreDefaultRotationMode(self, POSE_SOURCE_MODE_UNSET);
    self->defaultPositionMode = POSE_SOURCE_MODE_UNSET;
    self->positionSpring = &g_defaultPositionSpring;
    self->velocitySpring = &g_defaultVelocitySpring;
    self->rotationSpring = &g_defaultRotationSpring;
    self->spinSpring = &g_defaultSpinSpring;
    self->positionRamp = &g_defaultPositionRamp;
    self->rotationRamp = &g_defaultRotationRamp;
    self->surfaceKind = 0;
    CopyMat3(&self->rot, &g_identityMatrix);
    CopyMat3(&self->worldRot, &g_identityMatrix);
    CopyMat3(&self->initialRot, &g_identityMatrix);
    SetListLinkOffset(&self->poseSources, offsetof(PoseSource, link));
}

// An object enters the live tree: it registers in the world, attaches its children and tells its
// listeners.
void AttachPlacedObject(PlacedObject* self)
{
    ListFrame it;
    BeginListWalk(&it, &self->children);
    self->desc->registerInWorld(self);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&it))) {
        child->desc->attach(child);
    }
    self->desc->sendNotification(self, OBJECT_NOTIFY_ATTACHED, self);
    EndListWalk(&it);
}

// Puts the object in the world. A root goes in the world's lists (one of its own for an object on
// the frame-step clock) and starts a cluster, merged with those of its activation groups; a child
// shares its parent's root and is frozen with it. The pose is then taken from the pose sources that
// drive it, and the script is told.
void RegisterPlacedObject(PlacedObject* self)
{
    RegisterObject(self);
    World* world = self->world;
    if (!self->parent) {
        self->root = self;
        if (self->frameStepClock) {
            AppendToList(&world->stepClockRoots, self);
        } else {
            AppendToList(&world->rootPlacedObjects, self);
            self->flags |= PLACED_FLAG_IN_ACTIVE_LISTS;
            AppendToList(&world->activeRoots, self);
            if (self->desc->flags & CLASS_FLAG_COLLIDER) {
                AppendToList(&world->updatedObjects, self);
            }
            // A cluster of its own at first, then merged with those of its activation groups' members
            s32 i = self->activationGroupCount;
            self->clusterOwner = self;
            self->cluster.head = self->cluster.tail = self;
            while (--i >= 0) {
                MergeActivationGroup(world, self->activationGroups[i]);
            }
        }
    } else {
        self->root = self->parent->root;
        if ((self->parent->flags & PLACED_FLAG_FROZEN) && self->desc->setFrozen) {
            self->desc->setFrozen(self, 1);
        }
    }
    if (self->positionSource) {
        Vec4 pos;
        Vec4 velocity;
        self->positionSource->vt->getPosition(self->positionSource, 0.0f, &pos, &velocity);
        self->descriptor()->setPosition(self, &pos);
        self->descriptor()->setVelocity(self, &velocity);
    }
    if (self->rotationSource) {
        Mat3 rot;
        Vec4 spin;
        self->rotationSource->vt->getRotation(self->rotationSource, 0.0f, &rot, &spin);
        self->descriptor()->setRotation(self, &rot);
        self->descriptor()->setSpin(self, &spin);
    }
    if (self->flags & PLACED_FLAG_CAMERA_TRACKED) {
        AddCameraTrackedObject(g_camera, self);
    }
    if (self->projector) {
        AppendToList(&self->world->projectors, self->projector);
    }
    if (self->desc->recomputeFrame) {
        self->desc->recomputeFrame(self);
    }
    TriggerScriptEvent(self, SCRIPT_EVENT_REGISTERED, 0, NULL);
    ResetRootRestFrames(self);
}

// An object leaves the live tree: it unregisters from the world, detaches its children and tells
// its listeners.
void DetachPlacedObject(PlacedObject* self)
{
    ListFrame it;
    BeginListWalk(&it, &self->children);
    self->desc->unregisterFromWorld(self);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&it))) {
        child->desc->detach(child);
    }
    self->desc->sendNotification(self, OBJECT_NOTIFY_DETACHED, self);
    EndListWalk(&it);
}

// Takes the object out of the world, undoing RegisterPlacedObject: a root leaves the world's lists
// and its cluster, the camera and the projector drop it, it is unfrozen, and the script is told.
void UnregisterPlacedObject(PlacedObject* self)
{
    UnregisterObject(self);
    World* world = self->world;
    if (!self->parent) {
        if (self->frameStepClock) {
            RemoveFromList(&world->stepClockRoots, self);
        } else {
            RemoveFromList(&world->rootPlacedObjects, self);
            if (self->flags & PLACED_FLAG_IN_ACTIVE_LISTS) {
                self->flags &= ~PLACED_FLAG_IN_ACTIVE_LISTS;
                RemoveFromList(&world->activeRoots, self);
                if (self->desc->flags & CLASS_FLAG_COLLIDER) {
                    RemoveFromList(&world->updatedObjects, self);
                }
            }
            DissolveObjectCluster(world, self->clusterOwner);
            self->clusterOwner = NULL;
            ClearList(&self->cluster);
        }
    }
    if (self->flags & PLACED_FLAG_CAMERA_TRACKED) {
        RemoveCameraTrackedObject(g_camera, self);
    }
    if (self->projector) {
        RemoveFromList(&self->world->projectors, self->projector);
    }
    if ((self->flags & PLACED_FLAG_FROZEN) && self->desc->setFrozen) {
        self->desc->setFrozen(self, 0);
    }
    ResetRootRestFrames(self);
    self->root = NULL;
    TriggerScriptEvent(self, SCRIPT_EVENT_UNREGISTERED, 0, NULL);
}

// Saves the object's pose as its initial frame: its position, and its rotation without the link
// record's fixed offsets, also as Euler angles.
void SavePlacedObjectInitialFrame(PlacedObject* self)
{
    self->initialPos = self->pos;
    self->initialRot = self->rot;
    self->descriptor()->removeFrameOffsetFromPose(self, &self->initialRot);
    ConvertMatrixToEulerAngles(&self->initialRot, &self->initialAngles);
}

// Moves the object under a new parent (or none) while keeping its world position, rotation,
// velocity and spin. A root culls itself and a child is culled by its parent, so the culling modes
// change when it becomes one or the other.
void ReparentPlacedObject(PlacedObject* self, BaseObject* parent)
{
    PlacedObject* newParent = (PlacedObject*)parent;
    Vec4 pos;
    Vec4 vel;
    Vec4 spin;
    Mat3 rot;
    Vec4 localVel;
    Vec4 localSpin;
    Vec4 parentVel;
    Vec4 parentSpin;
    if (self->parent == newParent) {
        return;
    }
    // Its world pose and motion, the motion relative to the world
    pos = self->worldPos;
    rot = self->worldRot;
    if (self->parent) {
        ComputeObjectMotionInFrame(self, NULL, &self->worldPos, &vel, &spin, NULL, NULL);
    } else {
        vel = self->velocity;
        spin = self->spin;
    }
    // Out of the old parent; the pose into the new parent's frame, the motion relative to it
    self->desc->removeFromParent(self);
    TransformPointBetweenFrames(NULL, newParent, &pos, &self->pos);
    TransformRotationBetweenFrames(NULL, newParent, &rot, &self->rot);
    if (newParent) {
        ComputeObjectMotionInFrame(newParent, NULL, &self->worldPos, &parentVel, &parentSpin, NULL, NULL);
        Vu0::Q(vel) = Vu0::Sub(Vu0::Q(vel), Vu0::Q(parentVel));
        Vu0::Q(spin) = Vu0::Sub(Vu0::Q(spin), Vu0::Q(parentSpin));
    }
    TransformDirectionBetweenFrames(NULL, newParent, &vel, &localVel);
    self->descriptor()->setVelocity(self, &localVel);
    TransformDirectionBetweenFrames(NULL, newParent, &spin, &localSpin);
    self->descriptor()->setSpin(self, &localSpin);
    // A root culls itself, a child is culled by its parent (unless set otherwise)
    if ((newParent == NULL) != (self->parent == NULL)) {
        if (!newParent) {
            self->visibilityMaskMode = PLACED_VISIBILITY_MASK_QUERIED;
            if (self->areaCullMode != PLACED_AREA_CULL_PER_PART) {
                self->areaCullMode = PLACED_AREA_CULL_WHOLE;
            }
            if (self->fadeCullMode != PLACED_FADE_CULL_PER_PART) {
                self->fadeCullMode = PLACED_FADE_CULL_WHOLE;
            }
        } else {
            self->visibilityMaskMode = PLACED_VISIBILITY_MASK_KEPT;
            if (self->areaCullMode != PLACED_AREA_CULL_PER_PART) {
                self->areaCullMode = PLACED_AREA_CULL_NONE;
            }
            if (self->fadeCullMode != PLACED_FADE_CULL_PER_PART) {
                if (self->fadeCullMode != PLACED_FADE_CULL_WHOLE || self->outerFadeDistance == DEFAULT_OUTER_FADE_DISTANCE) {
                    self->fadeCullMode = PLACED_FADE_CULL_NONE;
                }
            }
        }
    }
    SavePlacedObjectInitialFrame(self);
    self->parent = newParent;
    self->desc->addToParent(self);
}

// Takes the object out of an intermediate frame: its pose and motion, given relative to frame,
// become relative to the world, and the result is its new initial pose.
void ReframePlacedObject(PlacedObject* self, PlacedObject* frame)
{
    Vec4 pos;
    Mat3 rot;
    Vec4 frameVel;
    Vec4 frameSpin;
    Vec4 vel;
    Vec4 spin;
    Vec4 newVel;
    Vec4 newSpin;
    TransformPointBetweenFrames(frame, NULL, &self->pos, &pos);
    self->descriptor()->setPosition(self, &pos);
    TransformRotationBetweenFrames(frame, NULL, &self->rot, &rot);
    self->descriptor()->setRotation(self, &rot);
    ComputeObjectMotionInFrame(frame->parent, NULL, &pos, &frameVel, &frameSpin, NULL, NULL);
    TransformDirectionBetweenFrames(frame, NULL, &self->velocity, &vel);
    TransformDirectionBetweenFrames(frame, NULL, &self->spin, &spin);
    Vu0::Set(newVel, Vu0::Add(Vu0::Q(frameVel), Vu0::Q(vel)));
    Vu0::Set(newSpin, Vu0::Add(Vu0::Q(frameSpin), Vu0::Q(spin)));
    self->descriptor()->setVelocity(self, &newVel);
    self->descriptor()->setSpin(self, &newSpin);
    self->initialPos = self->pos;
    self->initialRot = self->rot;
}

// After loading: resolves the ids of the link record and of the aim's target, saves the initial
// frame, binds the model's bones and does the same for each child.
void PostLoadPlacedObject(PlacedObject* self)
{
    ListFrame frame;
    ResolveLinkRecordObjects(self);
    SavePlacedObjectInitialFrame(self);
    TargetAimPoseSource* aim = self->targetAimSource;
    if (aim && aim->targetId != OBJECT_ID_NONE) {
        BaseObject* target = FindNearestObjectById(self->world, aim->targetId, self);
        if (target) {
            SetAimTarget(self, target);
        }
    }
    BindModelBones(&self->model, self);
    for (BaseObject* child = (BaseObject*)self->children.head; child; child = child->next) {
        if (child->desc->postLoad) {
            child->desc->postLoad(child);
        }
    }
}

// Starts the object's sound with its own ranges, volume and pitch.
static inline void StartOwnSound(PlacedObject* self)
{
    SoundParams* sound = self->soundParams;
    StartSoundEffect(sound->soundId, &sound->sound, self, NULL, sound->farRange, sound->nearRange, sound->baseVolume,
                     sound->pitch, sound->dopplerScale, &sound->interval, NULL);
}

// Starts a placed object once its world is loaded: its start animation, its model, its projector
// (sized by the bounding radius when it has no size of its own), its sound, then its children. The
// objects its start-removal list names are started and taken out of the tree.
void StartPlacedObject(PlacedObject* self)
{
    ListFrame it;
    BeginListWalk(&it, &self->children);
    StartObject(self);
    if (self->animationStart && (self->animationStart->anim || self->animationStart->key != OBJECT_ID_NONE)) {
        AppendQueuedCall(self->world, (QueuedCallFn)PlayStartAnimation, self, 0, 0);
    }
    StartPlacedObjectModel(&self->model, self);
    if (self->projector) {
        if (!HasTextureProjectorSize(self->projector)) {
            SetTextureProjectorNearHalfWidth(self->projector, self->boundRadius);
            SetTextureProjectorFarHalfWidth(self->projector, self->boundRadius * 0.5f);
        }
        if (self->projector->shadowCasterId != OBJECT_ID_NONE) {
            self->projector->shadowCaster =
                (ShadowCaster*)FindNearestObjectById(self->world, self->projector->shadowCasterId, self);
            if (self->projector->shadowCaster) {
                BuildShadowPackets(self->projector->shadowCaster, self->projector);
            }
        }
        PrepareTextureProjector(self->projector);
    }
    // Its sound, unless it has none (id -1)
    if (self->soundParams) {
        if (self->soundParams->soundId == -1) {
            self->soundParams = NULL;
        }
        if (self->soundParams) {
            StartOwnSound(self);
        }
    }
    if (self->model.morphWeightCount) {
        self->morphSources = (PoseSource**)AllocateZeroedFrontMemory(self->model.morphWeightCount * sizeof(PoseSource*));
    }
    // The objects its start-removal list names (itself included): started when attached, then out
    // of their parents
    for (StartRemovalNode* node = self->removedAtStart; node; node = node->next) {
        BaseObject* removed;
        if (MatchesObjectId(self, node->id)) {
            removed = self;
        } else {
            removed = FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, node->id, self);
            if (!removed) {
                continue;
            }
        }
        if (IsObjectAttached(removed) && removed != self) {
            removed->desc->start(removed);
        }
        removed->desc->removeFromParent(removed);
    }
    self->removedAtStart = NULL;
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&it))) {
        child->desc->start(child);
    }
    EndListWalk(&it);
}

// The animation a start record names: its own, or the nearest one of its key.
static inline Animation* FindStartAnimation(PlacedObject* self, AnimationStart* start)
{
    if (start->anim) {
        return start->anim;
    }
    return (Animation*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED, start->key, self);
}

// Starts the animation the object's start record names, from a time given in seconds, as a fraction
// of its length, or where the animation's path is nearest to the object.
void PlayStartAnimation(PlacedObject* self)
{
    AnimationStart* start = self->animationStart;
    Animation* anim = FindStartAnimation(self, start);
    if (!anim) {
        return;
    }
    TargetBinding binding;
    f32 startTime;
    switch (start->mode) {
    case ANIMATION_START_AT_TIME:
        startTime = start->value;
        break;
    case ANIMATION_START_AT_FRACTION:
        startTime = ClampBetween(start->value, 0.0f, 1.0f) * anim->length;
        break;
    case ANIMATION_START_AT_POSITION:
        FindNearestAnimationPathTime(anim, self, 0.0f, &self->pos, &startTime, NULL, NULL);
        break;
    default:
        return;
    }
    binding.key = anim->subjectId;
    binding.object = self;
    CreateAnimationPlayer(anim, self, 1, &binding, 0, NULL, startTime, start->speedScale);
}

// Resolves an object's table of links: finds the object of each id and, as its flags say, stores it
// in self, starts it and makes self its listener.
void ResolveObjectLinks(BaseObject* self, s32 count, ObjectLink* links)
{
    World* world = self->world;
    for (s32 i = 0; i < count; i++) {
        ObjectLink* link = &links[i];
        s32 findFlags = (link->flags & OBJECT_LINK_SEARCH_WORLD) ? OBJECT_SEARCH_WORLD : OBJECT_SEARCH_DESCENDANTS;
        if (link->flags & OBJECT_LINK_SEARCH_UNATTACHED) {
            findFlags |= OBJECT_SEARCH_UNATTACHED;
        }
        BaseObject* found = FindFirstObjectById(world, findFlags, link->id, self);
        if (found) {
            if (!(link->flags & OBJECT_LINK_NO_STORE)) {
                *(void**)((u8*)self + link->offset) = found;
            }
            if (!(link->flags & OBJECT_LINK_NO_START)) {
                StartAndDetachObject(found);
            }
            if (link->flags & OBJECT_LINK_LISTEN) {
                AddObjectListener(found, self);
            }
        }
    }
}

// Updates an object and, while it stays attached, each placed object below it.
void UpdateObjectTree(PlacedObject* self, f32 dt)
{
    ListFrame it;
    if (self->desc->update) {
        self->desc->update(self, dt);
    }
    if (!IsObjectAttached(self)) {
        return;
    }
    BeginListWalk(&it, &self->children);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&it))) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            UpdateObjectTree((PlacedObject*)child, dt);
        }
    }
    EndListWalk(&it);
}

// Updates a placed object each frame: its model's animators, its projector, its outline's pulse,
// its pose sources and its script.
void UpdatePlacedObject(PlacedObject* self, f32 dt)
{
    UpdateModelAnimators(&self->model, self, dt);
    if (self->projector) {
        UpdateTextureProjector(self->projector, dt);
    }
    if (self->outlinePulse) {
        UpdateOutlinePulse(self, dt);
    }
    ListFrame it;
    BeginListWalk(&it, &self->poseSources);
    PoseSource* source;
    while ((source = NextInList<PoseSource>(&it))) {
        if (source->vt->update) {
            source->vt->update(source, dt);
        }
    }
    EndListWalk(&it);
    void* arg = &dt;
    TriggerScriptEvent(self, SCRIPT_EVENT_UPDATE, 1, &arg);
}

// Makes each part of the object's model collect its lights again when it is next drawn.
void InvalidateObjectLighting(PlacedObject* self)
{
    for (s32 i = 0; i < self->model.partCount; i++) {
        ModelPartState* state = &self->model.partStates[i];
        state->lightFrame = -1;
    }
}

// Recomputes the world frame after the pose changes.
void RecomputePlacedObjectFrame(PlacedObject* self)
{
    if (self->desc->computeWorldFrame) {
        self->desc->computeWorldFrame(self);
    }
}

// Sets the object's world rotation to a product (MulRotation, mul_rotation.h).
static inline void SetWorldRotationToProduct(PlacedObject* self, const Mat3& a, const Mat3& b)
{
    const u128* aRows = (const u128*)&a;
    u128 a0 = aRows[0];
    u128 a1 = aRows[1];
    u128 a2 = aRows[2];
    const u128* bRows = (const u128*)&b;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Mat3 r;
    Vec4 w;    // the fourth row, which a rotation product leaves unset
    Vu0::Q(x) = Vu0::RotateRows(a0, a1, a2, bRows[0]);
    r.r[0] = x;
    Vu0::Q(y) = Vu0::RotateRows(a0, a1, a2, bRows[1]);
    r.r[1] = y;
    Vu0::Q(z) = Vu0::Q(r.r[2]) = Vu0::RotateRows(a0, a1, a2, bRows[2]);
    self->worldRot = r;
}

// Computes the object's world position and rotation from its pose in its parent's frame (or the
// followed object's, as its link record says), then what depends on them: a root's visibility mask,
// its projector, its children's world frames, and the link constraint of a two-segment chain, due
// again at both ends.
void ComputePlacedObjectWorldFrame(PlacedObject* self)
{
    LinkRecord* link = self->linkRecord;
    PlacedObject* frame;
    if (link && (link->flags & LINK_FOLLOWS_FRAME)) {
        frame = (link->flags & LINK_FOLLOW_POSITION) ? link->followed : self->parent;
        if (frame) {
            Vu0::Q(self->worldPos) = Vu0::Add(Vu0::Rotate(frame->worldRot, Vu0::Q(self->pos)), Vu0::Q(frame->worldPos));
        } else {
            self->worldPos = self->pos;
        }
        link = self->linkRecord;
        frame = (link->flags & LINK_FOLLOW_ROTATION) ? link->followed : self->parent;
        if (frame) {
            SetWorldRotationToProduct(self, frame->worldRot, self->rot);
        } else {
            self->worldRot = self->rot;
        }
    } else {
        PlacedObject* parent = self->parent;
        if (parent) {
            Vu0::Q(self->worldPos) = Vu0::Add(Vu0::Rotate(parent->worldRot, Vu0::Q(self->pos)), Vu0::Q(parent->worldPos));
            MulRotationInto(&self->worldRot, parent->worldRot, self->rot);
        } else {
            self->worldPos = self->pos;
            self->worldRot = self->rot;
        }
    }
    s32 maskMode = self->visibilityMaskMode;
    if (maskMode == PLACED_VISIBILITY_MASK_QUERIED) {
        if (self->world->visibilityAreaTree) {
            FindVisibilityAreasOfSphere(self->world->visibilityAreaTree, self->boundRadius, &self->worldPos, &self->visibilityMask);
        } else {
            self->visibilityMask = VISIBILITY_ALL_AREAS;
        }
    }
    if (self->projector) {
        SetTextureProjectorPosition(self->projector, &self->worldPos);
        // One that throws a light turns with the object: it points down the object's own z axis
        if (self->projector->image && self->projector->image->kind == MATERIAL_KIND_PROJECTED_LIGHT) {
            Vec4 dir;
            Vu0::Q(dir) = Vu0::MulX(Vu0::Q(self->worldRot.r[2]), Vu0::Scalar(-1.0f));
            SetTextureProjectorDirection(self->projector, &dir);
            SetTextureProjectorUp(self->projector, &self->worldRot.r[1]);
        }
    }
    for (BaseObject* child = (BaseObject*)self->children.head; child; child = child->next) {
        if (child->desc->computeWorldFrame) {
            child->desc->computeWorldFrame(child);
        }
    }
    LinkRecord* chain = self->linkRecord;
    if (chain && (chain->flags & (LINK_RESOLVED | LINK_TWO_SEGMENT_CHAIN)) == (LINK_RESOLVED | LINK_TWO_SEGMENT_CHAIN)) {
        chain->upperSegment->linkRecord->chainDirty = 1;
        chain->lowerSegment->linkRecord->chainDirty = 1;
    }
}

// Nothing to prepare before a move; classes that apply forces override it.
void BeginPlacedObjectMove(PlacedObject* self, f32 dt)
{
}

// True when the pose source gives the pose itself: it exists and is not self-driven.
#define POSE_FROM_SOURCE(source, mode) ((source) != NULL && (source)->mode != POSE_SOURCE_MODE_SELF_DRIVEN)

// Moves the object over a frame. The position and rotation come from its pose sources, or are
// integrated from its velocity, acceleration and spin; then each placed child moves. parentMoved: a
// parent has moved, and will recompute this object's frame.
void MovePlacedObject(PlacedObject* self, f32 dt, s32 parentMoved)
{
    PoseSource* positionSource = self->positionSource;
    PoseSource* rotationSource = self->rotationSource;
    s32 moved = parentMoved;
    // Unless both pose sources give the pose, the step's forces are gathered first
    if (!POSE_FROM_SOURCE(positionSource, positionMode) || !POSE_FROM_SOURCE(rotationSource, rotationMode)) {
        Vu0::Q(self->spinAcceleration) = Vu0::Q(self->acceleration) = Vu0::Zero();
        self->descriptor()->stepBeforeMove(self, g_gameClock.dt);
    }
    // The position: from its pose source, or p += v dt + a dt^2 / 2 and v += a dt
    if (POSE_FROM_SOURCE(positionSource, positionMode)) {
        ApplyPoseSourcePosition(positionSource);
        moved = 1;
    } else if (!IsVelocityNegligible(&self->velocity) || !IsAccelerationNegligible(&self->acceleration)) {
        moved = 1;
        Vu0::Q(self->pos) = Vu0::MulAddX2(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(g_gameClock.dt),
                                          Vu0::Q(self->acceleration), Vu0::Scalar(g_gameClock.dt * (g_gameClock.dt * 0.5f)));
        Vu0::Q(self->velocity) = Vu0::MulAddX(Vu0::Q(self->velocity), Vu0::Q(self->acceleration),
                                              Vu0::LoadScalar(g_gameClock.dt));
    }
    // The rotation: from its pose source, or turned by the mean of the old and new spin over dt
    if (POSE_FROM_SOURCE(rotationSource, rotationMode)) {
        ApplyPoseSourceRotation(rotationSource);
        moved = 1;
    } else if (!IsSpinNegligible(&self->spin) || !IsSpinAccelerationNegligible(&self->spinAcceleration)) {
        GameClock* clock = &g_gameClock;
        Vec4 oldSpin;
        Vec4 turn;
        Mat3 turnRotation;
        oldSpin = self->spin;
        Vu0::Q(self->spin) = Vu0::MulAddX(Vu0::Q(self->spin), Vu0::Q(self->spinAcceleration),
                                                     Vu0::LoadScalar(clock->dt));
        moved = 1;
        Vu0::Q(turn) = Vu0::MulXSum(Vu0::Q(oldSpin), Vu0::Scalar(clock->dt * 0.5f), Vu0::Q(self->spin),
                                    Vu0::Scalar(clock->dt * 0.5f));
        BuildRotationFromVector(&turn, &turnRotation);
        MulRotationInto(&self->rot, turnRotation, self->rot);
        OrthonormalizeMatrix(&self->rot);
    }
    // Move the placed children; anything moved recomputes the frame unless the caller will
    ListFrame it;
    BeginListWalk(&it, &self->children);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&it))) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            PlacedObject* placed = (PlacedObject*)child;
            placed->descriptor()->move(placed, dt, moved);
        }
    }
    if (moved && !parentMoved && self->desc->recomputeFrame) {
        self->desc->recomputeFrame(self);
    }
    EndListWalk(&it);
}

// AccumulateFrameChain for a moment ahead: the position, rotation, velocity and spin self is to have relative
// to top in lead seconds, from what each object between them expects for itself. Any output may be null.
void ComputeObjectFrameAhead(PlacedObject* self, PlacedObject* top, f32 lead, Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    PlacedObject* chain[16];
    Vec4 sumPos;
    Vec4 sumVel;
    Vec4 sumSpin;
    Mat3 sumRot;
    Mat3 levelRot;
    Vec4 levelPos;
    Vec4 levelVel;
    Vec4 levelSpin;
    s32 depth = 0;
    // The chain from self up to top, then down it, composing each object's pose and motion
    while (self != top) {
        chain[depth++] = self;
        LinkRecord* rec = self->linkRecord;
        if (rec && (rec->flags & LINK_FOLLOWS_FRAME)) {
            self = rec->followed;
        } else {
            self = self->parent;
        }
    }
    sumRot = g_identityMatrix;
    sumPos = g_zeroVector;
    sumVel = g_zeroVector;
    sumSpin = g_zeroVector;
    for (depth--; depth >= 0; depth--) {
        self = chain[depth];
        if (pos || vel) {
            // position += R p; velocity += R v + spin x (R p)
            self->descriptor()->getPositionAhead(self, lead, &levelPos, &levelVel);
            Vu0::Q(levelPos) = Vu0::RotateXyz(sumRot, Vu0::Q(levelPos));
            Vu0::Q(sumPos) = Vu0::Add(Vu0::Q(sumPos), Vu0::Q(levelPos));
            if (vel) {
                Vu0::Q(sumVel) = Vu0::Add(Vu0::Add(Vu0::Q(sumVel), Vu0::Rotate(sumRot, Vu0::Q(levelVel))),
                                          Vu0::Cross(Vu0::Q(sumSpin), Vu0::Q(levelPos)));
            }
        }
        self->descriptor()->getRotationAhead(self, lead, &levelRot, &levelSpin);
        if (spin || vel) {
            Vu0::Q(sumSpin) = Vu0::Add(Vu0::Q(sumSpin), Vu0::Rotate(sumRot, Vu0::Q(levelSpin)));
        }
        sumRot = MulRotation(sumRot, levelRot);
    }
    if (pos) {
        *pos = sumPos;
    }
    if (rot) {
        *rot = sumRot;
    }
    if (vel) {
        *vel = sumVel;
    }
    if (spin) {
        *spin = sumSpin;
    }
}

// Converts a position, rotation, velocity and spin from self's frame to top's as the frames are to be in
// lead seconds. Any may be null.
void TransformStateAhead(PlacedObject* self, PlacedObject* top, f32 lead, Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    Mat3 frameRot;
    Vec4 framePos;
    Vec4 frameVel;
    Vec4 frameSpin;
    Vec4 offset;
    ComputeObjectFrameAhead(self, top, lead, (pos || vel) ? &framePos : NULL, &frameRot, vel ? &frameVel : NULL,
                             (spin || vel) ? &frameSpin : NULL);
    // pos' = P + R pos; vel' = V + R vel + W x (R pos); spin' = W + R spin; rot' = R rot
    if (pos || vel) {
        if (pos) {
            Vu0::Q(offset) = Vu0::Rotate(frameRot, Vu0::Q(*pos));
            Vu0::Q(*pos) = Vu0::Add(Vu0::Q(framePos), Vu0::Q(offset));
        } else {
            offset = g_zeroVector;
        }
    }
    if (vel) {
        Vu0::Q(*vel) = Vu0::Add(Vu0::Add(Vu0::Q(frameVel), Vu0::Rotate(frameRot, Vu0::Q(*vel))),
                                Vu0::Cross(Vu0::Q(frameSpin), Vu0::Q(offset)));
    }
    if (spin) {
        Vu0::Q(*spin) = Vu0::Add(Vu0::Q(frameSpin), Vu0::Rotate(frameRot, Vu0::Q(*spin)));
    }
    if (rot) {
        *rot = MulRotation(frameRot, *rot);
    }
}

// Builds the transform to draw the object with: src when there is one, or the object's own world
// frame without fades.
void BuildPlacedObjectTransform(PlacedObject* self, FadedTransform* src, FadedTransform* dst)
{
    if (src) {
        if (src != dst) {
            *dst = *src;
        }
    } else {
        BuildScaledTransformMatrix(&self->worldPos, &self->worldRot, &g_unitScale, &dst->matrix);
        dst->outerFade = dst->innerFade = 1.0f;
    }
}

// Queues the object's drop shadow: the world's shadow cone (a disk of radius 100 with its tip 100
// below), placed at the object, upright, and scaled to the shadow's radius and depth.
void QueueObjectShadow(PlacedObject* self, Camera* camera, FadedTransform* transform)
{
    Vec4 scale;
    FadedTransform shadow;
    Vu0::Q(scale) = Vu0::FromFloats(self->shadowRadiusScale, self->shadowRadiusScale, self->shadowDepthScale);
    BuildPlacedObjectTransform(self, transform, &shadow);
    BuildScaledTransformMatrix((const Vec4*)shadow.matrix.m[3], &g_identityMatrix, &scale, &shadow.matrix);
    PlacedObject* cone = (PlacedObject*)self->world->keyedObjects[WORLD_KEYED_SHADOW_CONE];
    if (cone) {
        cone->descriptor()->queueModelParts(cone, camera, &shadow);
    }
}

// Takes a scale out of a rotation: their product, inverseScale holding the inverse of the scale.
static inline void RemoveScaleFromRotation(Mat3* out, const Mat3& inverseScale, const Mat3& rotation)
{
    const u128* p = (const u128*)&inverseScale;
    u128 a0 = p[0];
    u128 a1 = p[1];
    u128 a2 = p[2];
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Mat3 r;
    Vec4 w;    // the fourth row, which a rotation product leaves unset
    Vu0::Q(x) = Vu0::Q(r.r[0]) = Vu0::RotateRows(a0, a1, a2, Vu0::Q(rotation.r[0]));
    Vu0::Q(y) = Vu0::Q(r.r[1]) = Vu0::RotateRows(a0, a1, a2, Vu0::Q(rotation.r[1]));
    Vu0::Q(z) = Vu0::Q(r.r[2]) = Vu0::RotateRows(a0, a1, a2, Vu0::Q(rotation.r[2]));
    *out = r;
}

// Draws the object, its placed children and its drop shadow for the camera, with a transform (null: the
// object's own frame). A hidden object, one outside the camera's areas, or one that culls as a whole and
// lies outside the camera's planes or beyond its draw distance is not drawn. The transform is faded by
// distance and by a fade in or out, and scaled by the pose source that gives a scale.
void DrawPlacedObjectTree(PlacedObject* self, Camera* camera, FadedTransform* transform)
{
    FadedTransform faded;
    if (self->hidden) {
        return;
    }
    if (self->areaCullMode == PLACED_AREA_CULL_WHOLE && (self->visibilityMask & camera->areaMask) != camera->areaMask) {
        return;
    }
    if (self->fadeCullMode == PLACED_FADE_CULL_WHOLE) {
        Vec4 radius;
        f32 fade;
        Vec4* position = transform ? (Vec4*)transform->matrix.m[3] : &self->worldPos;
        u128 toObject = Vu0::Sub(Vu0::Q(*position), Vu0::Q(camera->position));
        u128 ones = Vu0::Ones();
        Vu0::Q(radius) = Vu0::FromFloat(self->boundRadius);
        u128 toDrawn = toObject;
        if ((Vu0::PlaneSigns(Vu0::Q(camera->planes[0]), Vu0::Q(camera->planes[1]), Vu0::Q(camera->planes[2]), toDrawn, ones,
                             Vu0::Q(radius)) ^ CAMERA_ALL_PLANES_INSIDE) != 0) {
            return;
        }
        if (!ComputeCameraDistanceFade(camera, toDrawn, &fade, self->boundRadius, self->outerFadeDistance)) {
            return;
        }
        if (fade != 1.0f) {
            BuildPlacedObjectTransform(self, transform, &faded);
            transform = &faded;
            faded.outerFade *= fade;
            toDrawn = Vu0::Sub(Vu0::Q(transform->matrix.m[3]), Vu0::Q(camera->position));
        }
        if (self->innerFadeDistance < self->outerFadeDistance) {
            if (!ComputeCameraDistanceFade(camera, toObject, &fade, self->boundRadius, self->innerFadeDistance)) {
                fade = 0.0f;
            }
            if (fade != 1.0f) {
                BuildPlacedObjectTransform(self, transform, &faded);
                transform = &faded;
                faded.innerFade *= fade;
                toDrawn = Vu0::Sub(Vu0::Q(transform->matrix.m[3]), Vu0::Q(camera->position));
            }
        }
    }
    if (self->objectFade) {
        BuildPlacedObjectTransform(self, transform, &faded);
        transform = &faded;
        faded.outerFade *= self->objectFade->level;
    }
    if (transform) {
        LinkRecord* link = self->linkRecord;
        // Not scaled with its parent: the parent's scale is taken out again
        if (link && (link->flags & LINK_OWN_DRAW_MATRIX) && link->unscaleByParent) {
            PlacedObject* parent = self->parent;
            if (parent) {
                PoseSource* source = parent->scaleSource;
                if (source && parent->linkRecord && (parent->linkRecord->flags & LINK_OWN_DRAW_MATRIX)) {
                    Mat3 unscale;
                    Mat3 rot;
                    source->vt->getScaleMatrix(source, &unscale);
                    unscale.r[0].x = 1.0f / unscale.r[0].x;
                    unscale.r[1].y = 1.0f / unscale.r[1].y;
                    unscale.r[2].z = 1.0f / unscale.r[2].z;
                    BuildPlacedObjectTransform(self, transform, &faded);
                    RemoveScaleFromRotation(&rot, unscale, *(Mat3*)&faded.matrix);
                    BuildMatrixFromRotationAndTranslation((const Vec4*)faded.matrix.m[3], &rot, &faded.matrix);
                    transform = &faded;
                }
            }
        }
    }
    PoseSource* source = self->scaleSource;
    if (source) {
        Mat3 scale;
        Mat4A scaling;
        source->vt->getScaleMatrix(source, &scale);
        BuildMatrixFromRotationAndTranslation(&g_zeroVector, &scale, &scaling);
        BuildPlacedObjectTransform(self, transform, &faded);
        faded.matrix = MultiplyMatrices(faded.matrix, scaling);
        transform = &faded;
    }
    self->descriptor()->draw(self, camera, transform);
    PlacedObject* child = (PlacedObject*)self->children.head;
    if (!transform) {
        for (; child; child = (PlacedObject*)child->next) {
            if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
                child->descriptor()->drawTree(child, camera, NULL);
            }
        }
    } else {
        for (; child; child = (PlacedObject*)child->next) {
            if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
                FadedTransform childTransform;
                Mat4A childMatrix;
                FadedTransform toOwnFrame;
                if (child->linkRecord && (child->linkRecord->flags & LINK_FOLLOWS_FRAME)) {
                    BuildMatrixFromRotationAndTranslation(&child->worldPos, &child->worldRot, &childMatrix);
                    InvertRigidTransform(&self->worldPos, &self->worldRot, &toOwnFrame.matrix);
                    childTransform.matrix = MultiplyMatrices(MultiplyMatrices(transform->matrix, toOwnFrame.matrix), childMatrix);
                } else {
                    BuildMatrixFromRotationAndTranslation(&child->pos, &child->rot, &childMatrix);
                    childTransform.matrix = MultiplyMatrices(transform->matrix, childMatrix);
                }
                childTransform.outerFade = transform->outerFade;
                childTransform.innerFade = transform->innerFade;
                child->descriptor()->drawTree(child, camera, &childTransform);
            }
        }
    }
    if (self->shadowRadiusScale > 0.0f) {
        QueueObjectShadow(self, camera, transform);
    }
}

// Draws the object's model, keeping the transform in the link record for the objects linked to it.
void DrawPlacedObject(PlacedObject* self, Camera* camera, FadedTransform* transform)
{
    self->descriptor()->updateLinkConstraint(self);
    LinkRecord* rec = self->linkRecord;
    if (rec && (rec->flags & LINK_OWN_DRAW_MATRIX)) {
        if (transform) {
            rec->hasDrawMatrix = 1;
            self->linkRecord->drawMatrix = transform->matrix;
        } else {
            rec->hasDrawMatrix = 0;
        }
    }
    self->descriptor()->queueModelParts(self, camera, transform);
}

// Queues a draw request for each visible part of the object's model. A part is skipped when its
// areas hide it from the camera, its sphere is outside the camera's planes, or its fades leave
// nothing of it. The bone matrices and morph weights are brought up to date only when some part is
// drawn.
void QueuePlacedObjectModelParts(PlacedObject* self, Camera* camera, FadedTransform* src)
{
    ModelPartRequest request;
    ModelPartState* state = NULL;
    s32 drawn = 0;
    FillMemory(&request, 0, sizeof(request));
    BuildPlacedObjectTransform(self, src, &request.transform);
    request.callback = DrawModelPart;
    request.obj = self;
    request.model = &self->model;
    f32 baseOuterFade = request.transform.outerFade;
    f32 baseInnerFade = request.transform.innerFade;
    // Each part: its state, its position, its culling and fades, then its request
    for (s32 i = 0; i < self->model.partCount; i++) {
        ModelPart* part = &self->model.parts[i];
        request.part = part;
        if (self->model.partStates) {
            state = request.state = &self->model.partStates[i];
            if (self->areaCullMode == PLACED_AREA_CULL_PER_PART && (state->areaMask & camera->areaMask) != camera->areaMask) {
                continue;
            }
        }
        // A shared mesh is already in world space
        if (self->flags & PLACED_FLAG_MESH_SHARED) {
            request.pos = part->pos;
        } else {
            TransformByMatrixWithW(&request.transform.matrix, &part->pos, 1.0f, &request.pos);
        }
        u128 toPart = Vu0::Sub(Vu0::Q(request.pos), Vu0::Q(camera->position));
        // Culled by the camera planes; culling per part also fades by distance, the whole part and then
        // its outlines
        if (self->fadeCullMode == PLACED_FADE_CULL_PER_PART) {
            Vec4 radiusVec;
            f32 fade;
            f32 radius = part->radius;
            u128 ones = Vu0::Ones();
            Vu0::Q(radiusVec) = Vu0::FromFloat(radius);
            if ((Vu0::PlaneSigns(Vu0::Q(camera->planes[0]), Vu0::Q(camera->planes[1]), Vu0::Q(camera->planes[2]), toPart, ones,
                                 Vu0::Q(radiusVec)) ^ CAMERA_ALL_PLANES_INSIDE) != 0) {
                continue;
            }
            if (!ComputeCameraDistanceFade(camera, toPart, &fade, radius, part->outerFadeDistance)) {
                continue;
            }
            request.transform.outerFade = baseOuterFade * fade;
            if (part->outlineCount && part->innerFadeDistance < part->outerFadeDistance) {
                if (!ComputeCameraDistanceFade(camera, toPart, &fade, part->radius, part->innerFadeDistance)) {
                    request.transform.innerFade = 0.0f;
                } else {
                    request.transform.innerFade = baseInnerFade * fade;
                }
            }
        } else {
            if (!src) {
                Vec4 radiusVec;
                u128 ones = Vu0::Ones();
                Vu0::Q(radiusVec) = Vu0::LoadX(part->radius);
                if ((Vu0::PlaneSigns(Vu0::Q(camera->planes[0]), Vu0::Q(camera->planes[1]), Vu0::Q(camera->planes[2]), toPart,
                                     ones, Vu0::Q(radiusVec)) ^ CAMERA_ALL_PLANES_INSIDE) != 0) {
                    continue;
                }
            }
            request.transform.outerFade = baseOuterFade;
            request.transform.innerFade = baseInnerFade;
        }
        // A facing fade: by how squarely the part's axis points at the camera, through its cubic
        if (part->angleFade) {
            Vec4 axis;
            FadedTransform* transform = &request.transform;
            u128 noAxis = Vu0::Q(g_zeroVector);
            u128 facingAxis = Vu0::Rotate(*transform, Vu0::Q(part->angleFade->axis));
            u128 len = Vu0::Length(facingAxis);
            if (Vu0::ToFloat(len) < 0.0001f) {
                facingAxis = noAxis;
            } else {
                facingAxis = Vu0::DivX(facingAxis, len);
            }
            Vu0::Set(axis, facingAxis);
            f32 facing = fabsf(Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(axis), Vu0::Q(g_camera->forward))));
            request.transform.outerFade *= ClampToRange(&g_unitRange, part->angleFade->cubic.Eval(facing));
        }
        // The part's state dims it to half until fadeUntil, ramping between the two
        if (state) {
            f32 goal = g_gameClock.elapsed < state->fadeUntil ? 0.5f : 1.0f;
            if (goal != state->fade) {
                state->fade = ApproachValueWithRamp(state->fade, goal, g_gameClock.dt, &g_fadeRampProfile.ramp, NULL);
            }
            request.transform.outerFade *= state->fade;
        }
        if (request.transform.outerFade <= 0.0f) {
            continue;
        }
        drawn = 1;
        // Sorted by a distance of its own, if it has one, or by its squared distance from the camera
        if (part->sortDepth != MODEL_PART_SORT_BY_DISTANCE) {
            request.depth = part->sortDepth;
        } else {
            request.depth = Vu0::ToFloat(Vu0::Dot(toPart, toPart));
        }
        request.group = part->drawGroup;
        request.transform.innerFade *= request.transform.outerFade;
        // A partly faded part is drawn with the translucent ones
        if (request.transform.outerFade != 1.0f) {
            switch (request.group) {
            case DRAW_GROUP_PARTS:
            case DRAW_GROUP_SORTED_PARTS:
            case DRAW_GROUP_PARTS_LATE:
            case DRAW_GROUP_SORTED_PARTS_LATE:
                request.group = DRAW_GROUP_TRANSLUCENT;
                break;
            case DRAW_GROUP_OUTLINES:
            case DRAW_GROUP_OUTLINES_LATE:
                request.group = DRAW_GROUP_TRANSLUCENT_ALTERNATE;
                break;
            }
        }
        MaterialAnimator* animator = part->animator;
        if (animator && animator->methods->followObject) {
            animator->methods->followObject(animator, self, &request);
        }
        // An extra matrix or a camera-facing turn applies to this request only
        if (part->matrix || part->cameraFacing) {
            Mat4A saved = request.transform.matrix;
            if (part->matrix) {
                request.transform.matrix = MultiplyMatrices(request.transform.matrix, *part->matrix);
            }
            if (part->cameraFacing) {
                BuildCameraFacingMatrix(self, camera, part->cameraFacing, &request.pos, &request.transform.matrix);
            }
            QueueDeferredRequest((DeferredRequest*)&request);
            request.transform.matrix = saved;
        } else {
            QueueDeferredRequest((DeferredRequest*)&request);
        }
    }
    if (drawn) {
        self->descriptor()->updateBoneMatrices(self, (ParentFrame*)src);
        if (self->morphSources) {
            for (s32 index = 0; index < self->model.morphWeightCount; index++) {
                if (self->morphSources[index]) {
                    ApplyPoseSourceMorphWeight(self->morphSources[index], index);
                } else {
                    self->model.morphWeights[index] = self->model.defaultMorphWeights[index];
                }
            }
        }
    }
}

// Draws the object's model as a flat beam from one point to another, its width across the line of
// sight. Nothing is drawn when the beam points straight at the viewer.
void DrawBeamBetweenPoints(PlacedObject* self, Camera* camera, Vec4* from, Vec4* to, f32 width, f32 fade)
{
    Mat3 basis;
    Vec4 toStart;
    FadedTransform out;
    Vu0::Q(basis.r[2]) = Vu0::Sub(Vu0::Q(*to), Vu0::Q(*from));
    Vu0::Q(toStart) = Vu0::Sub(Vu0::Q(*from), Vu0::Q(camera->position));
    Vu0::Q(basis.r[1]) = Vu0::Cross(Vu0::Q(toStart), Vu0::Q(basis.r[2]));
    u128 len = NormalizeVectorOr(basis.r[1], g_zeroVector);
    // The beam's model is 100 units long; the third axis completes the basis
    if (Vu0::ToFpuFloat(len) > 0.01f) {
        Vu0::Q(basis.r[0]) = Vu0::Cross(Vu0::Q(basis.r[1]), Vu0::Q(basis.r[2]));
        Vu0::Q(basis.r[0]) = Vu0::DivX(Vu0::Q(basis.r[0]), Vu0::Length(Vu0::Q(basis.r[0])));
        Vu0::Q(basis.r[1]) = Vu0::MulX(Vu0::Q(basis.r[1]), Vu0::Scalar(width));
        Vu0::Q(basis.r[2]) = Vu0::MulX(Vu0::Q(basis.r[2]), Vu0::Scalar(0.01f));
        BuildMatrixFromRotationAndTranslation(from, &basis, &out.matrix);
        out.outerFade = out.innerFade = fade;
        self->descriptor()->queueModelParts(self, camera, &out);
    }
}

// Gives the object and the placed objects below it an outline color of their own (RGBA).
void SetObjectTreeOutlineColor(PlacedObject* self, u32 rgba)
{
    ListFrame frame;
    self->model.outlineColorWord = rgba;
    self->model.outlineFlags |= MODEL_OUTLINE_OWN_COLOR;
    for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            SetObjectTreeOutlineColor(child, rgba);
        }
    }
}

// Gives the object an outline color of its own (RGBA).
void SetObjectOutlineColor(PlacedObject* self, u32 rgba)
{
    self->model.outlineColorWord = rgba;
    self->model.outlineFlags |= MODEL_OUTLINE_OWN_COLOR;
}

// Pulses the outline color of the object and the objects below it between the pulse's two colors,
// given as hue (degrees), saturation and value (0 to 255).
void UpdateOutlinePulse(PlacedObject* self, f32 dt)
{
    Vec4 hsv;
    OutlinePulse* pulse = self->outlinePulse;
    f32 blend = Sine(FloatRemainder(g_gameClock.time, pulse->period) * TWO_PI / pulse->period) * 0.5f + 0.5f;
    Vu0::Q(hsv) = Vu0::Add(Vu0::MulX(Vu0::Q(pulse->highColor), Vu0::Scalar(blend)),
                           Vu0::MulX(Vu0::Q(pulse->lowColor), Vu0::Scalar(1.0f - blend)));
    Vec4 rgb;
    Rgba color;
    ConvertHsv255ToRgb255(&hsv, &rgb);
    color.r = (s32)rgb.x;
    color.g = (s32)rgb.y;
    color.b = (s32)rgb.z;
    color.a = OUTLINE_ALPHA_FULL;
    SetObjectTreeOutlineColor(self, color.word);
}

// Hands every model part of the object and of its placed children to the portrait window that shows
// it: they are drawn in the portrait group and lit by the window's light.
void SetObjectTreePortraitWindow(PlacedObject* self, PortraitWindow* window)
{
    ListFrame frame;
    for (s32 i = 0; i < self->model.partCount; i++) {
        ModelPart* part = &self->model.parts[i];
        part->drawGroup = DRAW_GROUP_PORTRAIT;
        part->portraitWindow = window;
    }
    for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            SetObjectTreePortraitWindow(child, window);
        }
    }
}

// Gives the object a fade if it has none, full when the object is attached and empty otherwise.
void EnsureObjectFade(PlacedObject* self)
{
    if (!self->objectFade) {
        self->objectFade = AddObjectFade(self);
        if (IsObjectAttached(self)) {
            self->objectFade->level = 1.0f;
        } else {
            self->objectFade->level = 0.0f;
        }
    }
}

// Fades the object in over time seconds (within a frame for 0), attaching it first when it is out
// of the tree.
void FadeInPlacedObject(Collider* self, f32 time)
{
    if (!IsObjectAttached(self) || self->objectFade) {
        EnsureObjectFade(self);
        self->desc->addToParent(self);
        if (time == 0.0f) {
            self->objectFade->rate = MaxF(0.0f, 1.0f - self->objectFade->level + 0.0001f);
        } else {
            self->objectFade->rate = 1.0f / time;
        }
    }
}

// Fades the object out over time seconds (within a frame for 0).
void FadeOutPlacedObject(Collider* self, f32 time)
{
    if (IsObjectAttached(self)) {
        EnsureObjectFade(self);
        if (time == 0.0f) {
            self->objectFade->rate = MinF(0.0f, -self->objectFade->level - 0.0001f);
        } else {
            self->objectFade->rate = -1.0f / time;
        }
    }
}

// Turns a model part's matrix, about its position pos, to face the camera (a billboard): first its
// x axis onto the camera's backward direction, then its z axis, flattened across the view, onto the
// camera's up. object and facing are unused.
void BuildCameraFacingMatrix(PlacedObject* object, Camera* camera, s32 facing, const Vec4* pos, Mat4A* matrix)
{
    Vec4 back;
    Mat3 rot;
    Mat4A turn;
    Mat4A offset;
    Vec4 scratch;
    Vu0::Set(scratch, Vu0::FromFloat(-1.0f));
    Vu0::Q(back) = Vu0::MulX(Vu0::Q(camera->forward), Vu0::Vec::Of(scratch).q);
    BuildShortestArcRotation((const Vec4*)matrix, &back, &rot);
    offset = *matrix;
    offset.m[3][0] -= pos->x;
    offset.m[3][1] -= pos->y;
    offset.m[3][2] -= pos->z;
    BuildMatrixFromRotationAndTranslation(&g_zeroVector, &rot, &turn);
    *matrix = MultiplyMatrices(turn, offset);
    Vu0::Q(scratch) = Vu0::Sub(Vu0::Q(matrix->m[2]), Vu0::MulX(Vu0::Q(back), Vu0::Dot(Vu0::Q(matrix->m[2]), Vu0::Q(back))));
    BuildShortestArcRotation(&scratch, &camera->up, &rot);
    BuildMatrixFromRotationAndTranslation(pos, &rot, &turn);
    *matrix = MultiplyMatrices(turn, *matrix);
}

// Copies a placed object with its children.
void ClonePlacedObject(PlacedObject* self, PlacedObject* src)
{
    ListFrame it;
    BeginListWalk(&it, &src->children);
    self->desc->copyFrom(self, src);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&it))) {
        CreateObjectCopy(child, self->world, self);
    }
    if ((self->desc->flags & CLASS_FLAG_COLLIDER) && !self->parent) {
        UpdateAnchorModeFlags((Collider*)self);
    }
    EndListWalk(&it);
}

// Copies a placed object without its children. The copy keeps its own place in the tree and in the
// world's lists, and gets its own link record, pose sources, projector, sound, outline pulse and
// springs.
void CopyPlacedObject(PlacedObject* self, PlacedObject* src)
{
    // What belongs to the copy itself: its place in the lists, its cluster, root and pose sources
    PlacedObject* savedClusterOwner = self->clusterOwner;
    PlacedObject* savedRoot = self->root;
    ListLink savedRootListLink = self->rootListLink;
    u64 savedInActiveLists = (self->flags >> PLACED_FLAG_IN_ACTIVE_LISTS_BIT) & 1;
    ListLink savedActiveRootLink = self->activeRootLink;
    ListLink savedClusterLink = self->clusterLink;
    ObjectList savedCluster = self->cluster;
    ObjectList savedPoseSources = self->poseSources;
    CopyObjectData(self, src);
    CopyPlacedObjectModel(&self->model, self, &src->model);
    if (self->linkRecord) {
        self->linkRecord = (LinkRecord*)CopyToFrontMemory(sizeof(LinkRecord), self->linkRecord);
    }
    // Put them back; the copy has no children of its own yet
    ClearList(&self->children);
    self->rootListLink = savedRootListLink;
    self->activeRootLink = savedActiveRootLink;
    self->clusterLink = savedClusterLink;
    self->cluster = savedCluster;
    self->clusterOwner = savedClusterOwner;
    self->root = savedRoot;
    self->flags = (self->flags & ~PLACED_FLAG_IN_ACTIVE_LISTS) | (savedInActiveLists << PLACED_FLAG_IN_ACTIVE_LISTS_BIT);
    self->poseSources = savedPoseSources;
    self->descriptor()->chooseActivePoseSources(self);
    // Its own copies of the pose sources and records of src
    if (src->restPoseSource) {
        self->restPoseSource = ClonePoseSource(src->restPoseSource, self->world, self);
        InsertPoseSource(self, self->restPoseSource);
    }
    if (src->targetAimSource) {
        self->targetAimSource = (TargetAimPoseSource*)ClonePoseSource(src->targetAimSource, self->world, self);
        InsertPoseSource(self, self->targetAimSource);
    }
    if (src->velocityAimSource) {
        self->velocityAimSource = (VelocityAimPoseSource*)ClonePoseSource(src->velocityAimSource, self->world, self);
        InsertPoseSource(self, self->velocityAimSource);
    }
    if (src->projector) {
        TextureProjector* projector = (TextureProjector*)TakePoolSlot(&self->world->projectorPool);
        CopyMemory(projector, src->projector, sizeof(TextureProjector));
        ClearListLinks((ListLink*)&projector->next);
        self->projector = projector;
        AppendToList(&self->world->projectors, projector);
    }
    if (src->soundParams) {
        self->soundParams = (SoundParams*)CopyToFrontMemory(sizeof(SoundParams), src->soundParams);
    }
    if (src->outlinePulse) {
        self->outlinePulse = (OutlinePulse*)CopyToFrontMemory(sizeof(OutlinePulse), src->outlinePulse);
    }
    if ((self->flags & PLACED_FLAG_CAMERA_TRACKED) && IsObjectAttached(self)) {
        AddCameraTrackedObject(g_camera, self);
    }
    // Springs other than the defaults are its own too
    if (self->positionSpring != &g_defaultPositionSpring) {
        self->positionSpring = (SpringGains*)CopyToFrontMemory(sizeof(SpringGains), self->positionSpring);
    }
    if (self->velocitySpring != &g_defaultVelocitySpring) {
        self->velocitySpring = (SpringGains*)CopyToFrontMemory(sizeof(SpringGains), self->velocitySpring);
    }
    if (self->rotationSpring != &g_defaultRotationSpring) {
        self->rotationSpring = (SpringGains*)CopyToFrontMemory(sizeof(SpringGains), self->rotationSpring);
    }
    if (self->spinSpring != &g_defaultSpinSpring) {
        self->spinSpring = (SpringGains*)CopyToFrontMemory(sizeof(SpringGains), self->spinSpring);
    }
}

// Starts the object's sound when it is attached during play; at load StartPlacedObject does.
void HandlePlacedObjectNotification(PlacedObject* self, s32 kind, void* arg)
{
    if (kind == OBJECT_NOTIFY_ATTACHED) {
        if (self->soundParams && g_gameClock.time != 0.0f && !self->soundParams->sound) {
            StartOwnSound(self);
        }
    }
}

// Sets the position (in the parent's frame) and tells the listeners the world position before.
void SetPlacedObjectPosition(PlacedObject* self, const Vec4* pos)
{
    MoveNotice notice;
    notice.before = self->worldPos;
    notice.object = self;
    self->pos = *pos;
    if (self->desc->recomputeFrame) {
        self->desc->recomputeFrame(self);
    }
    if (self->positionSource) {
        UnsettlePoseSource(self->positionSource);
    }
    self->desc->sendNotification(self, OBJECT_NOTIFY_MOVED, &notice);
}

// Sets the rotation (in the parent's frame) and tells the listeners.
void SetPlacedObjectRotation(PlacedObject* self, const Mat3* rot)
{
    self->rot = *rot;
    if (self->desc->recomputeFrame) {
        self->desc->recomputeFrame(self);
    }
    if (self->rotationSource) {
        UnsettlePoseSource(self->rotationSource);
    }
    self->desc->sendNotification(self, OBJECT_NOTIFY_ROTATED, self);
}

// Sets the velocity, which wakes the object when it is not negligible.
void SetPlacedObjectVelocity(PlacedObject* self, const Vec4* velocity)
{
    self->velocity = *velocity;
    if (self->positionSource) {
        UnsettlePoseSource(self->positionSource);
    }
    if (!IsVelocityNegligible(velocity)) {
        ResetRootRestFrames(self);
    }
}

// Sets the velocity from three floats.
void SetPlacedObjectVelocityFromFloats(PlacedObject* self, f32 x, f32 y, f32 z)
{
    Vec4 velocity;
    velocity.x = x;
    velocity.y = y;
    velocity.z = z;
    self->descriptor()->setVelocity(self, &velocity);
}

// Sets the spin, which wakes the object when it is not negligible.
void SetPlacedObjectSpin(PlacedObject* self, const Vec4* spin)
{
    self->spin = *spin;
    if (self->rotationSource) {
        UnsettlePoseSource(self->rotationSource);
    }
    if (!IsSpinNegligible(spin)) {
        ResetRootRestFrames(self);
    }
}

// Sets the spin from three floats.
void SetPlacedObjectSpinFromFloats(PlacedObject* self, f32 x, f32 y, f32 z)
{
    Vec4 spin;
    spin.x = x;
    spin.y = y;
    spin.z = z;
    self->descriptor()->setSpin(self, &spin);
}

// Sets the velocity from a vector in the object's own frame.
void SetPlacedObjectLocalVelocity(PlacedObject* self, const Vec4* localVel)
{
    Vec4 velocity;
    Vu0::Q(velocity) = Vu0::Rotate(self->rot, Vu0::Q(*localVel));
    self->descriptor()->setVelocity(self, &velocity);
}

// The velocity in the object's own frame.
void GetPlacedObjectLocalVelocity(PlacedObject* self, Vec4* out)
{
    Vu0::Q(*out) = Vu0::RotateTransposed(self->rot, Vu0::Q(self->velocity));
}

// Moves self to other's world position and rotation, with its velocity and spin and, for two
// two-segment chains, its angle. Each placed child follows other's child of the same id.
void CopyPlacedObjectFrame(PlacedObject* self, PlacedObject* other)
{
    Vec4 pos;
    Vec4 vel;
    Vec4 spin;
    Mat4A rot;
    TransformPointBetweenFrames(NULL, self->parent, &other->worldPos, &pos);
    TransformRotationBetweenFrames(NULL, self->parent, &other->worldRot, (Mat3*)&rot);
    ConvertMotionBetweenObjectFrames(other->parent, self->parent, &other->worldPos, &other->velocity,
                                     &other->spin, NULL, NULL, &vel, &spin, NULL, NULL);
    self->descriptor()->setPosition(self, &pos);
    self->descriptor()->setRotation(self, (Mat3*)&rot);
    self->descriptor()->setVelocity(self, &vel);
    self->descriptor()->setSpin(self, &spin);
    if (self->linkRecord && (self->linkRecord->flags & LINK_TWO_SEGMENT_CHAIN)
        && other->linkRecord && (other->linkRecord->flags & LINK_TWO_SEGMENT_CHAIN)) {
        self->linkRecord->chainTwist = other->linkRecord->chainTwist;
        self->linkRecord->chainTwistRate = other->linkRecord->chainTwistRate;
    }
    // Each placed child copies the frame of other's child with its id, unless its link record
    // gives its frame
    for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
        if (!(child->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
            continue;
        }
        PlacedObject* match = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_CHILDREN, child->id, other);
        if (!match || !(match->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
            continue;
        }
        if (child->linkRecord && (child->linkRecord->flags & LINK_FOLLOWS_FRAME)) {
            continue;
        }
        child->descriptor()->copyFrameFrom(child, match);
    }
}

// The motion of a world point as the frames from self up to top carry it, in top's frame:
// its velocity (each level's own, plus the point's orbit around it), the summed spin, its
// acceleration (each level's own, plus the centripetal and tangential terms) and the summed angular
// acceleration. Any output may be null.
void ComputeObjectMotionInFrame(PlacedObject* self, PlacedObject* top, Vec4* point, Vec4* vel, Vec4* spin, Vec4* accel,
                                Vec4* spinAccel)
{
    PlacedObject* chain[16];
    Vec4 sumSpin;
    Vec4 sumSpinAccel;
    Vec4 vec;
    Vec4 orbitVel;
    Vec4 levelVec;
    Vec4 centripetal;
    Vec4 tangential;
    if (vel) {
        Vu0::Q(*vel) = Vu0::Zero();
    }
    if (accel) {
        Vu0::Q(*accel) = Vu0::Zero();
    }
    Vu0::Q(sumSpin) = Vu0::Zero();
    Vu0::Q(sumSpinAccel) = Vu0::Zero();
    // The chain from self up to top, through the followed object of one that follows another
    PlacedObject* link = self;
    PlacedObject** cursor = chain;
    while (link != top) {
        *cursor++ = link;
        LinkRecord* rec = link->linkRecord;
        link = rec && (rec->flags & LINK_FOLLOWS_FRAME) ? rec->followed : link->parent;
    }
    PlacedObject* prev = NULL;
    // Down from the top: sum the spins and their accelerations, and add each level's motion of the
    // point
    for (cursor--; cursor >= chain; cursor--) {
        link = *cursor;
        if (vel || spin || accel) {
            TransformDirectionBetweenFrames(prev, top, &link->spin, &vec);
            Vu0::Q(sumSpin) = Vu0::Add(Vu0::Q(sumSpin), Vu0::Q(vec));
        }
        if (spinAccel || accel) {
            TransformDirectionBetweenFrames(prev, top, &link->spinAcceleration, &vec);
            Vu0::Q(sumSpinAccel) = Vu0::Add(Vu0::Q(sumSpinAccel), Vu0::Q(vec));
        }
        if (vel || accel) {
            Vec4* at = cursor > chain ? &cursor[-1]->worldPos : point;
            Vu0::Q(vec) = Vu0::Sub(Vu0::Q(*at), Vu0::Q(link->worldPos));
            TransformDirectionBetweenFrames(NULL, top, &vec, &vec);
            Vu0::Q(orbitVel) = Vu0::Cross(Vu0::Q(sumSpin), Vu0::Q(vec));
            if (vel) {
                Vu0::Q(*vel) = Vu0::Add(Vu0::Q(*vel), Vu0::Q(orbitVel));
                TransformDirectionBetweenFrames(prev, top, &link->velocity, &levelVec);
                Vu0::Q(*vel) = Vu0::Add(Vu0::Q(*vel), Vu0::Q(levelVec));
            }
            if (accel) {
                Vu0::Q(centripetal) = Vu0::Cross(Vu0::Q(sumSpin), Vu0::Q(orbitVel));
                Vu0::Q(*accel) = Vu0::Add(Vu0::Q(*accel), Vu0::Q(centripetal));
                Vu0::Q(tangential) = Vu0::Cross(Vu0::Q(sumSpinAccel), Vu0::Q(vec));
                Vu0::Q(*accel) = Vu0::Add(Vu0::Q(*accel), Vu0::Q(tangential));
                TransformDirectionBetweenFrames(prev, top, &link->acceleration, &levelVec);
                Vu0::Q(*accel) = Vu0::Add(Vu0::Q(*accel), Vu0::Q(levelVec));
            }
        }
        prev = link;
    }
    if (spin) {
        *spin = sumSpin;
    }
    if (spinAccel) {
        *spinAccel = sumSpinAccel;
    }
}

// Composes the position, rotation, velocity and spin of each frame from self up to top (through a
// followed object instead of the parent, for a link record that says so). Each output, which may be
// null, is an array of depthCount entries: entry 0 is self relative to top, the next its parent,
// and those past the chain top itself.
void AccumulateFrameChain(PlacedObject* self, PlacedObject* top, s32 depthCount, Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    PlacedObject* chain[16];
    Vec4 sumPos;
    Vec4 sumVel;
    Vec4 sumSpin;
    Mat3 sumRot;
    Mat3 previousRot;   // the last level's product, kept as well
    Vec4 work0;
    Vec4 work1;
    Vec4 work2;
    Mat3 product;
    s32 depth = 0;
    while (self != top) {
        chain[depth++] = self;
        LinkRecord* rec = self->linkRecord;
        if (rec && (rec->flags & LINK_FOLLOWS_FRAME)) {
            self = rec->followed;
        } else {
            self = self->parent;
        }
    }
    sumPos = g_zeroVector;
    sumRot = g_identityMatrix;
    sumVel = g_zeroVector;
    sumSpin = g_zeroVector;
    // Depths beyond the chain hold the top's own frame
    while (depth < depthCount) {
        depthCount--;
        if (pos) {
            pos[depthCount] = sumPos;
        }
        if (rot) {
            rot[depthCount] = sumRot;
        }
        if (vel) {
            vel[depthCount] = sumVel;
        }
        if (spin) {
            spin[depthCount] = sumSpin;
        }
    }
    // Down from the top: position += R p, velocity += R v + spin x (R p), spin += R w, R = R r;
    // each depth asked for is stored
    for (depth--; depth >= 0; depth--) {
        self = chain[depth];
        if (pos || vel) {
            Vu0::Q(work0) = Vu0::RotateXyz(sumRot, Vu0::Q(self->pos));
            Vu0::Q(sumPos) = Vu0::Add(Vu0::Q(sumPos), Vu0::Q(work0));
            if (vel) {
                Vu0::Q(work1) = Vu0::Rotate(sumRot, Vu0::Q(self->velocity));
                Vu0::Q(work2) = Vu0::Cross(Vu0::Q(sumSpin), Vu0::Q(work0));
                Vu0::Q(sumVel) = Vu0::Add(Vu0::Q(sumVel), Vu0::Q(work1));
                Vu0::Q(sumVel) = Vu0::Add(Vu0::Q(sumVel), Vu0::Q(work2));
            }
        }
        if (spin || vel) {
            Vu0::Q(work0) = Vu0::Rotate(sumRot, Vu0::Q(self->spin));
            Vu0::Q(sumSpin) = Vu0::Add(Vu0::Q(sumSpin), Vu0::Q(work0));
        }
        const u128* levelRot = (const u128*)&self->rot;
        u128 row0 = Vu0::Q(sumRot.r[0]);
        u128 row1 = Vu0::Q(sumRot.r[1]);
        u128 row2 = Vu0::Q(sumRot.r[2]);
        Vu0::Q(work0) = Vu0::RotateRows(row0, row1, row2, levelRot[0]);
        product.r[0] = work0;
        Vu0::Q(work1) = Vu0::RotateRows(row0, row1, row2, levelRot[1]);
        product.r[1] = work1;
        Vu0::Q(work2) = Vu0::Q(product.r[2]) = Vu0::RotateRows(row0, row1, row2, levelRot[2]);
        previousRot = product;
        sumRot = product;
        if (depth < depthCount) {
            if (pos) {
                pos[depth] = sumPos;
            }
            if (rot) {
                rot[depth] = sumRot;
            }
            if (vel) {
                vel[depth] = sumVel;
            }
            if (spin) {
                spin[depth] = sumSpin;
            }
        }
        DebugCheckVector(&sumPos);
    }
}

// Converts a position, rotation, velocity and spin from self's frame to that of its ancestor top.
// Any may be null.
void TransformStateToAncestorFrame(PlacedObject* self, PlacedObject* top, Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    Mat3 frameRot;
    Vec4 framePos;
    Vec4 frameVel;
    Vec4 frameSpin;
    Mat3 work;
    // The frame from self up to top, then each value through it
    AccumulateFrameChain(self, top, 1, (pos || vel) ? &framePos : NULL, &frameRot, vel ? &frameVel : NULL,
                         (spin || vel) ? &frameSpin : NULL);
    if (pos || vel) {
        if (pos) {
            Vu0::Q(work.r[0]) = Vu0::Rotate(frameRot, Vu0::Q(*pos));
            Vu0::Q(*pos) = Vu0::Add(Vu0::Q(framePos), Vu0::Q(work.r[0]));
        } else {
            work.r[0] = g_zeroVector;
        }
    }
    if (vel) {
        Vu0::Q(work.r[1]) = Vu0::Rotate(frameRot, Vu0::Q(*vel));
        Vu0::Q(work.r[2]) = Vu0::Cross(Vu0::Q(frameSpin), Vu0::Q(work.r[0]));
        Vu0::Q(frameVel) = Vu0::Add(Vu0::Q(frameVel), Vu0::Q(work.r[1]));
        Vu0::Q(*vel) = Vu0::Add(Vu0::Q(frameVel), Vu0::Q(work.r[2]));
    }
    if (spin) {
        Vu0::Q(work.r[0]) = Vu0::Rotate(frameRot, Vu0::Q(*spin));
        Vu0::Q(*spin) = Vu0::Add(Vu0::Q(frameSpin), Vu0::Q(work.r[0]));
    }
    if (rot) {
        work = MulRotation(frameRot, *rot);
        *rot = work;
    }
}

// Converts a point from one object's frame to another's (null: the world).
void TransformPointBetweenFrames(PlacedObject* from, PlacedObject* to, Vec4* in, Vec4* out)
{
    Vec4 world;
    Vec4 local;
    if (from != to) {
        if (from) {
            Vu0::Q(world) = Vu0::Rotate(from->worldRot, Vu0::Q(*in));
            Vu0::Q(world) = Vu0::Add(Vu0::Q(from->worldPos), Vu0::Q(world));
            in = &world;
        }
        if (to) {
            Vu0::Q(local) = Vu0::Sub(Vu0::Q(*in), Vu0::Q(to->worldPos));
            Vu0::Q(*out) = Vu0::RotateTransposed(to->worldRot, Vu0::Q(local));
            return;
        }
    }
    *out = *in;
}

// Converts a direction from one object's frame to another's (null: the world).
void TransformDirectionBetweenFrames(PlacedObject* from, PlacedObject* to, const Vec4* in, Vec4* out)
{
    Vec4 world;
    Vec4 local;
    if (from != to) {
        if (from) {
            Vu0::Q(world) = Vu0::Rotate(from->worldRot, Vu0::Q(*in));
            in = &world;
        }
        if (to) {
            Vu0::Q(local) = Vu0::RotateTransposed(to->worldRot, Vu0::Q(*in));
            *out = local;
            return;
        }
    }
    *out = *in;
}

// Converts a rotation from one object's frame to another's (null: the world).
void TransformRotationBetweenFrames(PlacedObject* from, PlacedObject* to, Mat3* in, Mat3* out)
{
    Mat3 world;
    Mat3 local;
    if (from != to) {
        if (from) {
            MulRotationInto(&world, from->worldRot, *in);
            in = &world;
        }
        if (to) {
            local = ComputeRotationInFrame(to->worldRot, *in);
            *out = local;
            return;
        }
    }
    *out = *in;
}

// Whether the pose source that gives the position or the rotation is self-driven: the object
// steers after it instead of being placed by it.
s32 HasSelfDrivenPoseSource(PlacedObject* self)
{
    PoseSource* source = self->positionSource;
    if (source && source->positionMode == POSE_SOURCE_MODE_SELF_DRIVEN) {
        return 1;
    }
    source = self->rotationSource;
    if (source && source->rotationMode == POSE_SOURCE_MODE_SELF_DRIVEN) {
        return 1;
    }
    return 0;
}

// Releases the self-driven pose sources that give the object's position and rotation.
void ReleaseSelfDrivenPoseSources(PlacedObject* self)
{
    while (self->positionSource && self->positionSource->positionMode == POSE_SOURCE_MODE_SELF_DRIVEN) {
        self->positionSource->vt->release(self->positionSource, 0);
    }
    while (self->rotationSource && self->rotationSource->rotationMode == POSE_SOURCE_MODE_SELF_DRIVEN) {
        self->rotationSource->vt->release(self->rotationSource, 0);
    }
}

// Converts the motion of a world point (velocity, spin, acceleration and angular acceleration) from
// one object's frame to another's (null: the world), through their common ancestor: from's own
// motion at the point is added and to's is taken away. A null input skips its output.
void ConvertMotionBetweenObjectFrames(PlacedObject* from, PlacedObject* to, Vec4* point, Vec4* inVel, Vec4* inSpin,
                                      Vec4* inAccel, Vec4* inSpinAccel, Vec4* outVel, Vec4* outSpin, Vec4* outAccel,
                                      Vec4* outSpinAccel)
{
    Vec4 vec[4];
    Vec4 motion[4];
    PlacedObject* root = FindCommonAncestor(from, to);
    // Each vector into the common ancestor's frame
    if (inVel) {
        TransformDirectionBetweenFrames(from, root, inVel, &vec[0]);
    }
    if (inSpin) {
        TransformDirectionBetweenFrames(from, root, inSpin, &vec[1]);
    }
    if (inAccel) {
        TransformDirectionBetweenFrames(from, root, inAccel, &vec[2]);
    }
    if (inSpinAccel) {
        TransformDirectionBetweenFrames(from, root, inSpinAccel, &vec[3]);
    }
    // Plus from's motion at the point, less to's
    if (from) {
        ComputeObjectMotionInFrame(from, root, point, inVel ? &motion[0] : NULL, inSpin ? &motion[1] : NULL,
                                   inAccel ? &motion[2] : NULL, inSpinAccel ? &motion[3] : NULL);
        if (inVel) {
            Vu0::Q(vec[0]) = Vu0::Add(Vu0::Q(vec[0]), Vu0::Q(motion[0]));
        }
        if (inSpin) {
            Vu0::Q(vec[1]) = Vu0::Add(Vu0::Q(vec[1]), Vu0::Q(motion[1]));
        }
        if (inAccel) {
            Vu0::Q(vec[2]) = Vu0::Add(Vu0::Q(vec[2]), Vu0::Q(motion[2]));
        }
        if (inSpinAccel) {
            Vu0::Q(vec[3]) = Vu0::Add(Vu0::Q(vec[3]), Vu0::Q(motion[3]));
        }
    }
    if (to) {
        ComputeObjectMotionInFrame(to, root, point, outVel ? &motion[0] : NULL, outSpin ? &motion[1] : NULL,
                                   outAccel ? &motion[2] : NULL, outSpinAccel ? &motion[3] : NULL);
        if (outVel) {
            Vu0::Q(vec[0]) = Vu0::Sub(Vu0::Q(vec[0]), Vu0::Q(motion[0]));
        }
        if (outSpin) {
            Vu0::Q(vec[1]) = Vu0::Sub(Vu0::Q(vec[1]), Vu0::Q(motion[1]));
        }
        if (outAccel) {
            Vu0::Q(vec[2]) = Vu0::Sub(Vu0::Q(vec[2]), Vu0::Q(motion[2]));
        }
        if (outSpinAccel) {
            Vu0::Q(vec[3]) = Vu0::Sub(Vu0::Q(vec[3]), Vu0::Q(motion[3]));
        }
    }
    // Then into to's frame
    if (outVel) {
        TransformDirectionBetweenFrames(root, to, &vec[0], outVel);
    }
    if (outSpin) {
        TransformDirectionBetweenFrames(root, to, &vec[1], outSpin);
    }
    if (outAccel) {
        TransformDirectionBetweenFrames(root, to, &vec[2], outAccel);
    }
    if (outSpinAccel) {
        TransformDirectionBetweenFrames(root, to, &vec[3], outSpinAccel);
    }
}

// Works out how an object steers toward the pose its pose sources give: the heading, pitch (null: it
// follows on the ground) and speed toward the target. The speed grows with the distance by a
// quadratic (curve, clamped to limits; null for the defaults) and the target's own velocity is
// added. Once there the object takes the target's heading and pitch, or keeps currentHeading when no
// source gives a rotation. dt is unused.
void ComputeFollowSteering(f32 dt, f32 currentHeading, PlacedObject* self, PaddedQuadratic* curve, ValueRange* limits,
                           f32* heading, f32* pitch, f32* speed)
{
    Vec4 offset;
    Vec4 pull;
    Vec4 direction;
    Vec4 targetPos;
    Vec4 targetVel;
    Vec4 targetSpin;
    Mat3 targetRot;
    if (!curve) {
        curve = &g_defaultFollowSpeedCurve;
    }
    if (!limits) {
        limits = &g_defaultFollowSpeedLimits;
    }
    // Where the pose sources would put the object, and how fast
    PoseSource* positionSource = self->positionSource;
    PoseSource* rotationSource = self->rotationSource;
    if (positionSource) {
        positionSource->vt->getPosition(positionSource, 0.0f, &targetPos, &targetVel);
    } else {
        targetPos = self->pos;
        targetVel = g_zeroVector;
    }
    if (rotationSource) {
        rotationSource->vt->getRotation(rotationSource, 0.0f, &targetRot, &targetSpin);
    } else {
        targetRot = self->rot;
        targetSpin = g_zeroVector;
    }
    Vu0::Set(offset, Vu0::Sub(Vu0::Q(targetPos), Vu0::Q(self->pos)));
    if (!pitch) {
        offset.z = 0.0f;
    }
    f32 distance = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(offset)));
    f32 targetSpeed = Vu0::ToFloat(Vu0::Length(Vu0::Q(targetVel)));
    // Arrived once within 25 and slower than 10; moving again beyond 50 or above 10
    switch (self->followState) {
    case FOLLOW_MOVING:
        if (distance < 25.0f && targetSpeed < 10.0f) {
            self->followState = FOLLOW_ARRIVED;
        }
        break;
    case FOLLOW_ARRIVED:
        if (distance > 50.0f || targetSpeed > 10.0f) {
            self->followState = FOLLOW_MOVING;
        }
        break;
    }
    // Moving: head along the pull toward the target (a clamped curve of the distance) plus its
    // velocity; arrived: along the pose source's rotation, or keep the heading
    switch (self->followState) {
    case FOLLOW_MOVING:
        if (distance > 0.0001f) {
            f32 pullSpeed = ClampBetween(curve->Eval(distance), limits->lo, limits->hi);
            Vu0::Q(pull) = Vu0::MulX(Vu0::Q(offset), Vu0::Scalar(pullSpeed / distance));
        } else {
            Vu0::Q(pull) = Vu0::Zero();
        }
        Vu0::Q(direction) = Vu0::Add(Vu0::Q(pull), Vu0::Q(targetVel));
        ConvertOffsetToSpherical(&direction, NULL, heading, pitch, speed);
        break;
    case FOLLOW_ARRIVED:
        if (rotationSource) {
            ConvertOffsetToSpherical(&targetRot.r[0], NULL, heading, pitch, NULL);
        } else {
            *heading = currentHeading;
            if (pitch) {
                *pitch = 0.0f;
            }
        }
        *speed = 0.0f;
        break;
    }
}

// Lists the object's children for a script; false once the list refuses one.
s32 ListObjectChildren(PlacedObject* self, ScriptListBuilder* builder)
{
    ListFrame walk;
    BeginListWalk(&walk, &self->children);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&walk))) {
        if (!AppendValueToScriptList(builder, &child)) {
            EndListWalk(&walk);
            return 0;
        }
    }
    EndListWalk(&walk);
    return 1;
}

// Creates a pose source driven by an animation track for the object.
PoseSource* CreateTrackPoseSource(BaseObject* owner)
{
    return CreatePoseSource(owner->world, (PlacedObject*)owner, &g_trackPoseSourceMethods);
}

// Reads the part of the level data every placed object has (docs/DISC.md, "Objects").
void LoadPlacedObject(PlacedObject* self, BufferedStream* stream)
{
    ReadStreamRotation(stream, &self->rot);
    ReadStreamVector3(stream, &self->pos);
    self->visibilityMaskMode = ReadStreamU8(stream);
    self->areaCullMode = ReadStreamU8(stream);
    self->fadeCullMode = ReadStreamU8(stream);
    self->visibilityMask = ReadStreamU32(stream);
    self->outerFadeDistance = ReadStreamFloat(stream);
    self->innerFadeDistance = ReadStreamFloat(stream);
    self->extentRadius = ReadStreamFloat(stream);
    self->boundRadius = ReadStreamFloat(stream);
    // An unset outer distance is as good as none; an unset inner one is no farther than the outer
    if (self->outerFadeDistance == FADE_DISTANCE_UNSET) {
        self->outerFadeDistance = DEFAULT_OUTER_FADE_DISTANCE;
    }
    if (self->innerFadeDistance == FADE_DISTANCE_UNSET) {
        f32 far = self->outerFadeDistance;
        self->innerFadeDistance = MinF(DEFAULT_INNER_FADE_DISTANCE, far);
    }
    ReadPropertyRecords(self, stream);
    ReadPlacedObjectModel(&self->model, stream, self);
    LoadLinkRecord(self, stream);
    if (self->desc->recomputeFrame) {
        self->desc->recomputeFrame(self);
    }
    self->morphPresetCount = ReadStreamU8(stream);
    self->morphPresets = (MorphPreset*)AllocateFrontMemory(self->morphPresetCount * sizeof(MorphPreset));
    for (s32 i = 0; i < self->morphPresetCount; i++) {
        MorphPreset* preset = &self->morphPresets[i];
        preset->key = ReadStreamS16(stream);
        preset->values = (f32*)AllocateFrontMemory(self->model.morphWeightCount * sizeof(f32));
        for (s32 j = 0; j < self->model.morphWeightCount; j++) {
            preset->values[j] = ReadStreamFloat(stream);
        }
    }
    LoadChildObjects(self->world, self, stream);
}

// Reads the object's link record, when it has one: a flag word, then the parts the flags select.
// Objects are kept by id until ResolveLinkRecordObjects.
void LoadLinkRecord(PlacedObject* self, BufferedStream* stream)
{
    s32 flags = ReadStreamU32(stream);
    if (flags) {
        LinkRecord* record = (LinkRecord*)AllocateZeroedFrontMemory(sizeof(LinkRecord));
        self->linkRecord = record;
        record->flags = flags;

        Mat3* outerRotation = &record->outerRotation;
        record->innerRotation = g_identityMatrix;
        *outerRotation = g_identityMatrix;
        if (flags & LINK_INNER_ROTATION) {
            ReadStreamRotation(stream, &record->innerRotation);
        }
        if (flags & LINK_OUTER_ROTATION) {
            ReadStreamRotation(stream, outerRotation);
        }
        if (flags & LINK_FOLLOWS_FRAME) {
            s32 id = ReadStreamS16(stream);
            if (id != OBJECT_ID_NONE) {
                record->followed = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_ANCESTORS, id, self);
            }
        }
        if (flags & LINK_CHAIN_SEGMENT) {
            record->chainOwnerId = ReadStreamS16(stream);
        }
        if (flags & LINK_TWO_SEGMENT_CHAIN) {
            record->lowerSegmentId = ReadStreamS16(stream);
            ReadStreamVector3(stream, &record->chainTarget);
            ReadStreamVector3(stream, &record->chainTipOffset);
            f32 angle = WrapAngle(ReadStreamFloat(stream));
            record->chainFlags = 0;
            record->restChainTwist = angle;
            record->chainTwist = angle;
        }
        if (flags & LINK_EYE) {
            record->eyeCenterId = ReadStreamS16(stream);
            record->gazeTargetId = ReadStreamS16(stream);
        }
        if (flags & LINK_OWN_DRAW_MATRIX) {
            record->unscaleByParent = ReadStreamU8(stream);
        }
    }
}

// Turns the ids of the link record into objects once every object is loaded.
void ResolveLinkRecordObjects(PlacedObject* self)
{
    LinkRecord* link = self->linkRecord;
    if (!link) {
        return;
    }
    s32 flags = link->flags | LINK_RESOLVED;
    link->flags = flags;
    if (flags & LINK_CHAIN_SEGMENT) {
        link->chainOwner = (PlacedObject*)FindNearestObjectById(self->world, link->chainOwnerId, self);
        link->chainDirty = 1;
    }
    if (link->flags & LINK_TWO_SEGMENT_CHAIN) {
        PlacedObject* lowerSegment = (PlacedObject*)FindNearestObjectById(self->world, link->lowerSegmentId, self);
        link->lowerSegment = lowerSegment;
        PlacedObject* chainParent = lowerSegment->parent;
        link->upperSegment = chainParent;
        link->chainTop = FindCommonAncestor(self, chainParent);
    }
    if (link->flags & LINK_EYE) {
        link->eyeCenter = FindNearestObjectById(self->world, link->eyeCenterId, self);
        link->gazeTarget = FindNearestObjectById(self->world, link->gazeTargetId, self);
    }
}

// Applies the link record's two fixed rotations to a pose source's pose: the inner one turns the
// rotation in the object's own frame, the outer one the rotation and the vector (a spin) in the
// parent's. Either output may be null.
void ApplyObjectFrameOffsetToPose(PlacedObject* self, Mat3* rotation, Vec4* offset)
{
    LinkRecord* link = self->linkRecord;
    if (link) {
        Mat3 result;
        if ((link->flags & LINK_INNER_ROTATION) && rotation) {
            MulRotationInto(&result, *rotation, link->innerRotation);
            *rotation = result;
        }
        if (link->flags & LINK_OUTER_ROTATION) {
            if (rotation) {
                result = MulRotation(link->outerRotation, *rotation);
                *rotation = result;
            }
            if (offset) {
                Vu0::Q(result.r[0]) = Vu0::Rotate(link->outerRotation, Vu0::Q(*offset));
                *offset = result.r[0];
            }
        }
    }
}

// Takes the link record's two fixed rotations out of a rotation again.
void RemoveObjectFrameOffsetFromPose(PlacedObject* self, Mat3* rotation)
{
    Mat3 result;
    LinkRecord* link = self->linkRecord;
    if (link) {
        if (link->flags & LINK_INNER_ROTATION) {
            Mat3 product;
            Vu0::MulTransposed(product, link->innerRotation, *rotation);
            result = product;
            *rotation = result;
        }
        if (link->flags & LINK_OUTER_ROTATION) {
            result = ComputeRotationInFrame(link->outerRotation, *rotation);
            *rotation = result;
        }
    }
}

// Stores a velocity given in the object's own frame, without waking the object as
// SetPlacedObjectLocalVelocity does.
void StorePlacedObjectLocalVelocity(PlacedObject* self, const Vec4* localVel)
{
    Vu0::Q(self->velocity) = Vu0::Rotate(self->rot, Vu0::Q(*localVel));
}

// Stores a spin given in the object's own frame, without waking the object.
void StorePlacedObjectLocalSpin(PlacedObject* self, const Vec4* localSpin)
{
    Vu0::Q(self->spin) = Vu0::Rotate(self->rot, Vu0::Q(*localSpin));
}

// The object's start record, made with no animation if it has none.
AnimationStart* EnsureAnimationStart(PlacedObject* self)
{
    if (!self->animationStart) {
        self->animationStart = (AnimationStart*)AllocateZeroedFrontMemory(sizeof(AnimationStart));
        self->animationStart->key = OBJECT_ID_NONE;
        self->animationStart->mode = ANIMATION_START_AT_TIME;
        self->animationStart->value = 0.0f;
        self->animationStart->speedScale = 1.0f;
    }
    return self->animationStart;
}

// Sets the radius of the object's drop shadow; it has none at 0.
void SetObjectShadowRadius(PlacedObject* self, f32 radius)
{
    self->shadowRadiusScale = radius * 0.01f;
}

// The radius of the object's drop shadow.
void GetObjectShadowRadius(PlacedObject* self, f32* out)
{
    *out = self->shadowRadiusScale * 100.0f;
}

// Sets how far below the object its drop shadow reaches.
void SetObjectShadowDepth(PlacedObject* self, f32 depth)
{
    self->shadowDepthScale = depth * 0.01f;
}

// How far below the object its drop shadow reaches.
void GetObjectShadowDepth(PlacedObject* self, f32* out)
{
    *out = self->shadowDepthScale * 100.0f;
}

// The object's projector, made if it has none.
TextureProjector* EnsureProjector(PlacedObject* self)
{
    if (!self->projector) {
        self->projector = (TextureProjector*)PopZeroedFreeSlot(&self->world->projectorPool);
        InitTextureProjector(self->projector);
        AppendToList(&self->world->projectors, self->projector);
    }
    return self->projector;
}

// Gives the object a projector, or takes it away.
void SetProjectorPresent(PlacedObject* self, s32 present)
{
    if (present) {
        EnsureProjector(self);
    } else if (self->projector) {
        RemoveFromList(&self->world->projectors, self->projector);
        AppendToList(&g_releasedProjectors, self->projector);
        self->projector = NULL;
    }
}

// Sets the image the object's projector casts, by its key.
void SetProjectorImage(PlacedObject* self, s32 key)
{
    SetTextureProjectorImage(EnsureProjector(self), key);
}

// Sets the projector's half-width at its near distance.
void SetProjectorNearHalfWidth(PlacedObject* self, f32 halfWidth)
{
    SetTextureProjectorNearHalfWidth(EnsureProjector(self), halfWidth);
}

// Sets the projector's half-width at its far distance.
void SetProjectorFarHalfWidth(PlacedObject* self, f32 halfWidth)
{
    SetTextureProjectorFarHalfWidth(EnsureProjector(self), halfWidth);
}

// Sets the distance the projection starts at.
void SetProjectorNearDistance(PlacedObject* self, f32 distance)
{
    SetTextureProjectorNearDistance(EnsureProjector(self), distance);
}

// Sets the distance the projection ends at.
void SetProjectorFarDistance(PlacedObject* self, f32 distance)
{
    SetTextureProjectorFarDistance(EnsureProjector(self), distance);
}

// Sets the projector's half-widths from the full angle of its cone, in degrees.
void SetProjectorAngle(PlacedObject* self, f32 degrees)
{
    SetTextureProjectorAngle(EnsureProjector(self), degrees);
}

// Sets the direction the top of the projected image faces.
void SetProjectorUp(PlacedObject* self, Vec4* up)
{
    SetTextureProjectorUp(EnsureProjector(self), up);
}

// Sets the id of the object whose rendered texture is projected.
void SetProjectorShadowCasterId(PlacedObject* self, s32 shadowCasterId)
{
    EnsureProjector(self)->shadowCasterId = shadowCasterId;
}

// The object's projector, or one with the default values when it has none.
TextureProjector* GetProjector(PlacedObject* self)
{
    if (self->projector) {
        return self->projector;
    }
    InitTextureProjector(&g_defaultProjector);
    return &g_defaultProjector;
}

// Whether the object has a projector.
void GetProjectorPresent(PlacedObject* self, s32* out)
{
    *out = self->projector != NULL;
}

// The key of the image the projector casts, or -1.
void GetProjectorImage(PlacedObject* self, s32* out)
{
    if (self->projector && self->projector->image) {
        *out = self->projector->image->key;
    } else {
        *out = -1;
    }
}

// The projector's half-width at its near distance.
void GetProjectorNearHalfWidth(PlacedObject* self, f32* out)
{
    *out = GetProjector(self)->nearHalfWidth;
}

// The projector's half-width at its far distance.
void GetProjectorFarHalfWidth(PlacedObject* self, f32* out)
{
    *out = GetProjector(self)->farHalfWidth;
}

// The distance the projection starts at.
void GetProjectorNearDistance(PlacedObject* self, f32* out)
{
    *out = GetProjector(self)->nearDistance;
}

// The distance the projection ends at.
void GetProjectorFarDistance(PlacedObject* self, f32* out)
{
    *out = GetProjector(self)->farDistance;
}

// The full angle of the projector's cone, in degrees.
void GetProjectorAngle(PlacedObject* self, f32* out)
{
    TextureProjector* projector = GetProjector(self);
    *out = 2.0f * (ArctangentOfRatio(projector->nearHalfWidth / projector->nearDistance, 1.0f) * DEGREES_PER_RADIAN);
}

// The direction the top of the projected image faces.
void GetProjectorUp(PlacedObject* self, Vec4* out)
{
    *out = GetProjector(self)->up;
}

// The object's rotation, without its link record's fixed offsets, as Euler angles in degrees.
void GetRotationDegrees(PlacedObject* self, f32* out)
{
    Mat3 rotation;
    rotation = self->rot;
    self->descriptor()->removeFrameOffsetFromPose(self, &rotation);
    ConvertMatrixToEulerAngles(&rotation, (Vec4*)out);
    for (s32 i = 0; i < 3; i++) {
        out[i] *= DEGREES_PER_RADIAN;
    }
}

// Sets the object's rotation from Euler angles in degrees, adding its link record's fixed offsets.
void SetRotationDegrees(PlacedObject* self, f32* degrees)
{
    f32 radians[4];
    Mat3 rotation;
    for (s32 i = 0; i < 3; i++) {
        radians[i] = degrees[i] * RADIANS_PER_DEGREE;
    }
    BuildEulerRotationMatrix((Vec4*)radians, &rotation);
    self->descriptor()->applyFrameOffsetToPose(self, &rotation, NULL);
    self->descriptor()->setRotation(self, &rotation);
}

// Creates the object's rest pose source and inserts it, if it has none.
void EnsureRestPoseSource(PlacedObject* self)
{
    if (!self->restPoseSource) {
        self->restPoseSource = CreatePoseSource(self->world, self, &g_restPoseSourceMethods);
        InsertPoseSource(self, self->restPoseSource);
    }
}

// Creates the object's aim pose source and inserts it, if it has none.
void EnsureTargetAimSource(PlacedObject* self)
{
    if (!self->targetAimSource) {
        self->targetAimSource = (TargetAimPoseSource*)CreatePoseSource(self->world, self, &g_targetAimPoseSourceMethods);
        InsertPoseSource(self, self->targetAimSource);
    }
}

// Chooses which of the object's pose sources gives each part of its pose: the first one whose mode for the
// part is set. When the position or rotation source changes, the object is no longer at rest, and is to
// reach the new source again.
void ChooseActivePoseSources(PlacedObject* self)
{
    PoseSource* positionSource = NULL;
    PoseSource* rotationSource = NULL;
    PoseSource* scaleSource = NULL;
    s32 i;
    // For each morph channel, the first that gives its weight: a track only those it has curves for
    if (self->morphSources) {
        FillMemory(self->morphSources, 0, self->model.morphWeightCount * sizeof(PoseSource*));
    }
    for (PoseSource* source = (PoseSource*)self->poseSources.head; source; source = source->link.next) {
        if (!positionSource && source->positionMode != POSE_SOURCE_MODE_UNSET) {
            positionSource = source;
        }
        if (!rotationSource && source->rotationMode != POSE_SOURCE_MODE_UNSET) {
            rotationSource = source;
        }
        if (!scaleSource && source->scaleMode != POSE_SOURCE_MODE_UNSET) {
            scaleSource = source;
        }
        if (source->morphMode == POSE_SOURCE_MODE_UNSET) {
            continue;
        }
        if (source->vt == &g_trackPoseSourceMethods) {
            TrackPoseSource* follower = (TrackPoseSource*)source;
            AnimationTrack* track = &follower->player->anim->tracks[follower->trackIndex];
            for (i = 0; i < track->morphCount; i++) {
                if (track->morphs[i] && !self->morphSources[i]) {
                    self->morphSources[i] = source;
                }
            }
        } else {
            for (i = 0; i < self->model.morphWeightCount; i++) {
                if (!self->morphSources[i]) {
                    self->morphSources[i] = source;
                }
            }
        }
    }
    // The end of the chain means none
    if (positionSource && positionSource->positionMode == POSE_SOURCE_MODE_END_OF_CHAIN) {
        positionSource = NULL;
    }
    if (rotationSource && rotationSource->rotationMode == POSE_SOURCE_MODE_END_OF_CHAIN) {
        rotationSource = NULL;
    }
    if (scaleSource && scaleSource->scaleMode == POSE_SOURCE_MODE_END_OF_CHAIN) {
        scaleSource = NULL;
    }
    if (self->morphSources) {
        for (i = 0; i < self->model.morphWeightCount; i++) {
            if (self->morphSources[i] && self->morphSources[i]->morphMode == POSE_SOURCE_MODE_END_OF_CHAIN) {
                self->morphSources[i] = NULL;
            }
        }
    }
    self->scaleSource = scaleSource;
    if (positionSource != self->positionSource || rotationSource != self->rotationSource) {
        ResetRootRestFrames(self);
        if (positionSource != self->positionSource) {
            self->positionSource = positionSource;
            if (positionSource) {
                UnsettlePoseSource(positionSource);
            }
        }
        if (rotationSource != self->rotationSource) {
            self->rotationSource = rotationSource;
            if (rotationSource) {
                UnsettlePoseSource(rotationSource);
            }
        }
    }
}

// Inserts the pose source into the object's list, which is ordered by key (highest first), ahead of
// those of an equal key, then lets the class choose its active pose sources again.
void InsertPoseSource(PlacedObject* self, PoseSource* source)
{
    ListFrame frame;
    PoseSource* before = (PoseSource*)self->poseSources.head;
    while (before && before->key > source->key) {
        before = before->link.next;
    }
    InsertBeforeInList(&self->poseSources, before, source);
    self->descriptor()->chooseActivePoseSources(self);
}

#define MAX_SORTED_POSE_SOURCES 20

// Re-inserts the object's pose sources into its list so they are ordered by key, largest first
// (equal keys stay in their old order); then lets the class choose its active pose sources again.
void SortPoseSources(PlacedObject* self)
{
    ListFrame walk;
    PoseSource* taken[MAX_SORTED_POSE_SOURCES];
    s32 n = 0;
    PoseSource* source;
    // Take every pose source out of the list...
    BeginListWalk(&walk, &self->poseSources);
    while ((source = NextInList<PoseSource>(&walk))) {
        taken[n++] = source;
        RemoveFromList(&self->poseSources, source);
    }
    // ...and put them back, last first, each before the first one of a key not above its own
    while (--n >= 0) {
        PoseSource* before = (PoseSource*)self->poseSources.head;
        source = taken[n];
        while (before && before->key > source->key) {
            before = before->link.next;
        }
        InsertBeforeInList(&self->poseSources, before, source);
    }
    self->descriptor()->chooseActivePoseSources(self);
    EndListWalk(&walk);
}

// The animation player started for the object: of the animation animationId, or any for
// OBJECT_ID_NONE. Null when there is none.
AnimationPlayer* FindObjectAnimationPlayer(PlacedObject* self, s32 animationId)
{
    ListFrame frame;
    for (AnimationPlayer* player = (AnimationPlayer*)self->world->animationPlayers.head; player; player = player->next) {
        if (player->object == self && (animationId == OBJECT_ID_NONE || MatchesObjectId(player->anim, animationId))) {
            return player;
        }
    }
    return NULL;
}

// The state walker of the object: on the graph of graphId, or any for OBJECT_ID_NONE. Null when
// there is none.
StateWalker* FindObjectStateWalker(PlacedObject* self, s32 graphId)
{
    ListFrame frame;
    for (StateWalker* walker = (StateWalker*)self->world->stateWalkers.head; walker; walker = walker->worldNext) {
        if (walker->object == self && (graphId == OBJECT_ID_NONE || MatchesObjectId(walker->graph, graphId))) {
            return walker;
        }
    }
    return NULL;
}

// The animation player that poses the object or the nearest object above it that one poses, or
// null.
AnimationPlayer* FindDrivingAnimationPlayer(PlacedObject* object)
{
    for (; object; object = object->parent) {
        if (object->positionSource && object->positionSource->vt == &g_trackPoseSourceMethods) {
            return ((TrackPoseSource*)object->positionSource)->player;
        }
        if (object->rotationSource && object->rotationSource->vt == &g_trackPoseSourceMethods) {
            return ((TrackPoseSource*)object->rotationSource)->player;
        }
    }
    return NULL;
}

// Adds a pose source to the object that offsets the pose of the next one down the list. It goes to *out,
// for the caller to set the offset, which is none at first.
void AddOffsetPoseSource(PlacedObject* self, s32 key, StoredPoseSource** out)
{
    if (self) {
        StoredPoseSource* source = (StoredPoseSource*)CreatePoseSource(self->world, self, &g_offsetPoseSourceMethods);
        source->key = key;
        InsertPoseSource(self, source);
        *out = source;
    }
}

// Whether the object and every placed object below it have a negligible velocity and spin.
s32 IsObjectTreeAtRest(PlacedObject* self)
{
    if (!IsVelocityNegligible(&self->velocity) || !IsSpinNegligible(&self->spin)) {
        return 0;
    }
    for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
        if ((child->desc->flags & CLASS_FLAG_PLACED_OBJECT) && !IsObjectTreeAtRest(child)) {
            return 0;
        }
    }
    return 1;
}

// The object moved: its root is no longer at rest.
void ResetRootRestFrames(PlacedObject* self)
{
    if (self->root) {
        self->root->restFrames = 0;
    }
}

// Sets the position spring to the default one times scale.
void SetScaledPositionSpring(PlacedObject* self, f32 scale)
{
    SpringGains gains;
    StoreScaledQuadword(&gains, scale, &g_defaultPositionSpring);
    SetPositionSpring(self, &gains);
}

// Sets the position spring. The object gets its own copy the first time; until then it shares the
// default.
void SetPositionSpring(PlacedObject* self, SpringGains* gains)
{
    if (self->positionSpring == &g_defaultPositionSpring) {
        self->positionSpring = (SpringGains*)AllocateFrontMemory(sizeof(SpringGains));
    }
    *self->positionSpring = *gains;
}

// Sets the velocity spring to the default one times scale.
void SetScaledVelocitySpring(PlacedObject* self, f32 scale)
{
    SpringGains gains;
    StoreScaledQuadword(&gains, scale, &g_defaultVelocitySpring);
    SetVelocitySpring(self, &gains);
}

// Sets the velocity spring, as SetPositionSpring.
void SetVelocitySpring(PlacedObject* self, SpringGains* gains)
{
    if (self->velocitySpring == &g_defaultVelocitySpring) {
        self->velocitySpring = (SpringGains*)AllocateFrontMemory(sizeof(SpringGains));
    }
    *self->velocitySpring = *gains;
}

// Sets the rotation spring to the default one times scale.
void SetScaledRotationSpring(PlacedObject* self, f32 scale)
{
    SpringGains gains;
    StoreScaledQuadword(&gains, scale, &g_defaultRotationSpring);
    SetRotationSpring(self, &gains);
}

// Sets the rotation spring, as SetPositionSpring.
void SetRotationSpring(PlacedObject* self, SpringGains* gains)
{
    if (self->rotationSpring == &g_defaultRotationSpring) {
        self->rotationSpring = (SpringGains*)AllocateFrontMemory(sizeof(SpringGains));
    }
    *self->rotationSpring = *gains;
}

// Sets the spin spring to the default one times scale.
void SetScaledSpinSpring(PlacedObject* self, f32 scale)
{
    SpringGains gains;
    StoreScaledQuadword(&gains, scale, &g_defaultSpinSpring);
    SetSpinSpring(self, &gains);
}

// Sets the spin spring, as SetPositionSpring.
void SetSpinSpring(PlacedObject* self, SpringGains* gains)
{
    if (self->spinSpring == &g_defaultSpinSpring) {
        self->spinSpring = (SpringGains*)AllocateFrontMemory(sizeof(SpringGains));
    }
    *self->spinSpring = *gains;
}

// Sets the position ramp to the default one with its speeds and acceleration times scale.
void SetScaledPositionRamp(PlacedObject* self, f32 scale)
{
    RampProfile profile;
    profile.ramp.maxSpeed = g_defaultPositionRamp.ramp.maxSpeed * scale;
    profile.ramp.endSpeed = g_defaultPositionRamp.ramp.endSpeed * scale;
    profile.ramp.rampTime = g_defaultPositionRamp.ramp.rampTime;
    profile.maxAccel = g_defaultPositionRamp.maxAccel * scale;
    SetPositionRamp(self, &profile);
}

// Sets the position ramp's largest acceleration to scale times the one that spans its speeds in its
// ramp time.
void SetPositionRampAccelScale(PlacedObject* self, f32 scale)
{
    RampProfile profile = *self->positionRamp;
    profile.maxAccel = scale * (profile.ramp.maxSpeed - profile.ramp.endSpeed) / profile.ramp.rampTime;
    SetPositionRamp(self, &profile);
}

// Sets the position ramp, as SetPositionSpring.
void SetPositionRamp(PlacedObject* self, RampProfile* profile)
{
    if (self->positionRamp == &g_defaultPositionRamp) {
        self->positionRamp = (RampProfile*)AllocateFrontMemory(sizeof(RampProfile));
    }
    *self->positionRamp = *profile;
}

// Sets the rotation ramp to the default one with its speeds and acceleration times scale.
void SetScaledRotationRamp(PlacedObject* self, f32 scale)
{
    RampProfile profile;
    profile.ramp.maxSpeed = g_defaultRotationRamp.ramp.maxSpeed * scale;
    profile.ramp.endSpeed = g_defaultRotationRamp.ramp.endSpeed * scale;
    profile.ramp.rampTime = g_defaultRotationRamp.ramp.rampTime;
    profile.maxAccel = g_defaultRotationRamp.maxAccel * scale;
    SetRotationRamp(self, &profile);
}

// Sets the rotation ramp's largest acceleration, as SetPositionRampAccelScale.
void SetRotationRampAccelScale(PlacedObject* self, f32 scale)
{
    RampProfile profile = *self->rotationRamp;
    profile.maxAccel = scale * (profile.ramp.maxSpeed - profile.ramp.endSpeed) / profile.ramp.rampTime;
    SetRotationRamp(self, &profile);
}

// Sets the rotation ramp, as SetPositionSpring.
void SetRotationRamp(PlacedObject* self, RampProfile* profile)
{
    if (self->rotationRamp == &g_defaultRotationRamp) {
        self->rotationRamp = (RampProfile*)AllocateFrontMemory(sizeof(RampProfile));
    }
    *self->rotationRamp = *profile;
}

// Sets the mode a new position source of the object's is given.
void SetDefaultPositionMode(PlacedObject* self, s8 mode)
{
    self->defaultPositionMode = mode;
}

// Sets the mode a new rotation source of the object's is given.
void SetDefaultRotationMode(PlacedObject* self, s8 mode)
{
    self->defaultRotationMode = mode;
}

// Pulls the object back to its own place on its position spring, or not: the rest pose source's
// position mode.
void SetRestPositionEnabled(PlacedObject* self, s32 enabled)
{
    SetRestPositionMode(self, enabled ? POSE_SOURCE_MODE_SPRING : POSE_SOURCE_MODE_UNSET);
}

// Keeps the object's activation group running wherever the camera is, or not.
void SetGroupAlwaysActive(PlacedObject* self, s32 enabled)
{
    SetGroupActivityMode(self, enabled ? PLACED_GROUP_MODE_FORCE_ON : PLACED_GROUP_MODE_NEAR_CAMERA);
}

// Sets how the object's activation group decides it is active (a PlacedGroupMode).
void SetGroupActivityMode(PlacedObject* self, u32 mode)
{
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | ((u64)(mode & 3) << PLACED_FLAG_GROUP_MODE_SHIFT);
}

// How the object's activation group decides it is active (a PlacedGroupMode).
void GetGroupActivityMode(PlacedObject* self, u32* out)
{
    *out = (u32)(self->flags >> PLACED_FLAG_GROUP_MODE_SHIFT) & 3;
}

// Sets the rest pose source's position mode (creating it if needed) and lets the class choose its
// active pose sources again.
void SetRestPositionMode(PlacedObject* self, s32 mode)
{
    EnsureRestPoseSource(self);
    self->restPoseSource->positionMode = mode;
    self->descriptor()->chooseActivePoseSources(self);
}

// Turns the object back to its own rotation on its rotation spring, or not: the rest pose source's
// rotation mode.
void SetRestRotationEnabled(PlacedObject* self, s32 enabled)
{
    SetRestRotationMode(self, enabled ? POSE_SOURCE_MODE_SPRING : POSE_SOURCE_MODE_UNSET);
}

// Sets the rest pose source's rotation mode (creating it if needed) and lets the class choose its
// active pose sources again.
void SetRestRotationMode(PlacedObject* self, s32 mode)
{
    EnsureRestPoseSource(self);
    self->restPoseSource->rotationMode = mode;
    self->descriptor()->chooseActivePoseSources(self);
}

// Sets the rest pose source's key (creating it if needed) and sorts the object's pose sources
// again.
void SetRestPoseSourceKey(PlacedObject* self, s32 key)
{
    EnsureRestPoseSource(self);
    self->restPoseSource->key = key;
    SortPoseSources(self);
}

// Sets the aim pose source's rotation mode (creating it if needed; a ramp is stored as a ramp
// that holds, never settled) and lets the class choose its active pose sources again.
void SetAimRotationMode(PlacedObject* self, s32 mode)
{
    EnsureTargetAimSource(self);
    if (mode == POSE_SOURCE_MODE_RAMP) {
        mode = POSE_SOURCE_MODE_RAMP_HOLD;
    }
    self->targetAimSource->rotationMode = mode;
    self->descriptor()->chooseActivePoseSources(self);
}

// Sets the aim pose source's range (creating the pose source if needed).
void SetAimRange(PlacedObject* self, f32 range)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->aimRange = range;
}

// The aim pose source's range, 0 when the object has none.
void GetAimRange(PlacedObject* self, f32* out)
{
    *out = self->targetAimSource ? self->targetAimSource->aimRange : 0.0f;
}

// Sets the aim pose source's yaw curve (creating the pose source if needed).
void SetAimYawCurve(PlacedObject* self, Vec4* curve)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->yaw.curve = *curve;
}

// The aim pose source's yaw curve, or a zero one when the object has none.
void GetAimYawCurve(PlacedObject* self, Vec4* out)
{
    *out = *(self->targetAimSource ? &self->targetAimSource->yaw.curve : &g_zeroCurve);
}

// Sets the aim pose source's yaw limits (creating the pose source if needed).
void SetAimYawLimits(PlacedObject* self, ValueRange* limits)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->yaw.limits = *limits;
}

// The aim pose source's yaw limits, or the unit range when the object has none.
void GetAimYawLimits(PlacedObject* self, ValueRange* out)
{
    *out = *(self->targetAimSource ? &self->targetAimSource->yaw.limits : &g_unitRange);
}

// Sets the aim pose source's pitch curve (creating the pose source if needed).
void SetAimPitchCurve(PlacedObject* self, Vec4* curve)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->pitch.curve = *curve;
}

// The aim pose source's pitch curve, or a zero one when the object has none.
void GetAimPitchCurve(PlacedObject* self, Vec4* out)
{
    *out = *(self->targetAimSource ? &self->targetAimSource->pitch.curve : &g_zeroCurve);
}

// Sets the aim pose source's pitch limits (creating the pose source if needed).
void SetAimPitchLimits(PlacedObject* self, ValueRange* limits)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->pitch.limits = *limits;
}

// The aim pose source's pitch limits, or the unit range when the object has none.
void GetAimPitchLimits(PlacedObject* self, ValueRange* out)
{
    *out = *(self->targetAimSource ? &self->targetAimSource->pitch.limits : &g_unitRange);
}

// Sets the aim pose source's near key (creating the pose source if needed).
void SetAimNearKey(PlacedObject* self, s32 key)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->nearKey = key;
}

// The aim pose source's near key, 0 when the object has none.
void GetAimNearKey(PlacedObject* self, s32* out)
{
    *out = self->targetAimSource ? self->targetAimSource->nearKey : 0;
}

// Sets the aim pose source's far key (creating the pose source if needed).
void SetAimFarKey(PlacedObject* self, s32 key)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->farKey = key;
}

// The aim pose source's far key, 0 when the object has none.
void GetAimFarKey(PlacedObject* self, s32* out)
{
    *out = self->targetAimSource ? self->targetAimSource->farKey : 0;
}

// Sets the id of the aim pose source's target (which PostLoadPlacedObject resolves).
void SetAimTargetId(PlacedObject* self, s32 id)
{
    EnsureTargetAimSource(self);
    self->targetAimSource->targetId = id;
}

// The id of the aim pose source's target, -1 when the object has none.
void GetAimTargetId(PlacedObject* self, s32* out)
{
    *out = self->targetAimSource ? self->targetAimSource->targetId : -1;
}

// Aims the object at the center of the target.
void SetAimTarget(PlacedObject* self, BaseObject* target)
{
    AssignAimTarget(self->targetAimSource, target, &g_zeroVector);
}

// The object aimed at, looked up by the aim's target id when it is not known yet.
void GetAimTarget(PlacedObject* self, BaseObject** out)
{
    *out = ResolveAimTarget(self->targetAimSource);
}

// Lets the aim turn the object again, after SetAimHold.
void ClearAimHold(PlacedObject* self)
{
    self->targetAimSource->hold = 0;
}

// Has the object keep the rotation it has instead of following its aim.
void SetAimHold(PlacedObject* self)
{
    self->targetAimSource->hold = 1;
}

// Creates the object's own velocity-aim pose source on first use (and inserts it in the pose source
// list), then sets its mode, tilt scale and sample time and lets the class choose its active pose
// sources again.
void SetVelocityAim(PlacedObject* self, s32 rotationMode, f32 tiltScale, f32 sampleTime)
{
    if (!self->velocityAimSource) {
        VelocityAimPoseSource* created =
            (VelocityAimPoseSource*)CreatePoseSource(self->world, self, &g_velocityAimPoseSourceMethods);
        self->velocityAimSource = created;
        InsertPoseSource(self, created);
    }
    self->velocityAimSource->rotationMode = rotationMode;
    self->velocityAimSource->tiltScale = tiltScale;
    self->velocityAimSource->sampleTime = sampleTime;
    self->descriptor()->chooseActivePoseSources(self);
}

// The object's aim spot: the first of its children (unattached ones too) with the aim spot id, or
// a new aim spot with that id.
AimSpot* FindOrCreateAimSpot(PlacedObject* self)
{
    BaseObject* spot = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_CHILDREN, AIM_SPOT_ID, self);
    if (!spot) {
        spot = CreateObject(CLASS_AIM_SPOT, self->world, self, AIM_SPOT_ID, -1);
    }
    return (AimSpot*)spot;
}

// Sets the attack mask of the object's aim spot (made if needed), unless mask is -1.
void SetAimSpotAttackMask(PlacedObject* self, s32 mask)
{
    AimSpot* spot = FindOrCreateAimSpot(self);
    if (mask != -1) {
        spot->attackMask = mask;
    }
}

// Sets the radius of the object's aim spot (made if needed).
void SetAimSpotRadius(PlacedObject* self, f32 radius)
{
    FindOrCreateAimSpot(self)->radius = radius;
}

// Enables or disables the object's aim spot (made if needed).
void SetAimSpotEnabled(PlacedObject* self, s32 enabled)
{
    FindOrCreateAimSpot(self)->enabled = enabled;
}

// Scales the speed of the object's scrolling textures.
void SetObjectScrollScale(PlacedObject* self, f32 scaleU, f32 scaleV)
{
    for (s32 i = 0; i < self->model.animatorCount; i++) {
        MaterialAnimator* animator = self->model.animators[i];
        if (animator->type == ANIMATOR_SCROLL) {
            SetScrollScale((ScrollAnimator*)animator, scaleU, scaleV);
        }
    }
}

// Sets the ratio of the crossfading textures of the object and the placed objects below it.
void SetObjectTreeCrossfadeRatio(PlacedObject* self, f32 ratio)
{
    ListFrame frame;
    for (s32 i = 0; i < self->model.animatorCount; i++) {
        MaterialAnimator* animator = self->model.animators[i];
        if (animator->type == ANIMATOR_CROSSFADE) {
            SetCrossfadeRatio((CrossfadeAnimator*)animator, ratio);
        }
    }
    for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            SetObjectTreeCrossfadeRatio(child, ratio);
        }
    }
}

// Makes the object's sound parameters, with their defaults, if it has none.
void EnsureSoundParams(PlacedObject* self)
{
    if (!self->soundParams) {
        InitSoundParams(&self->soundParams);
    }
}

// Sets the object's sound, without starting it.
void SetObjectSoundId(PlacedObject* self, s32 soundId)
{
    EnsureSoundParams(self);
    self->soundParams->soundId = soundId;
}

// Stops the object's sound and starts another in its place.
void ChangeObjectSound(PlacedObject* self, s32 soundId)
{
    EnsureSoundParams(self);
    EndPlayingSound(self->soundParams->sound, 0);
    self->soundParams->soundId = soundId;
    StartOwnSound(self);
}

// The object's sound, or -1.
void GetObjectSoundId(PlacedObject* self, s32* out)
{
    *out = self->soundParams ? self->soundParams->soundId : -1;
}

// Sets how far the object's sound is heard.
void SetObjectSoundFarRange(PlacedObject* self, f32 range)
{
    EnsureSoundParams(self);
    self->soundParams->farRange = range;
}

// How far the object's sound is heard.
void GetObjectSoundFarRange(PlacedObject* self, f32* out)
{
    *out = self->soundParams ? self->soundParams->farRange : 3000.0f;
}

// Sets the distance within which the object's sound is at full volume.
void SetObjectSoundNearRange(PlacedObject* self, f32 range)
{
    EnsureSoundParams(self);
    self->soundParams->nearRange = range;
}

// Sets the shortest and longest time between two plays of the object's sound.
void SetObjectSoundInterval(PlacedObject* self, ValueRange* interval)
{
    EnsureSoundParams(self);
    self->soundParams->interval = *interval;
}

// The distance within which the object's sound is at full volume.
void GetObjectSoundNearRange(PlacedObject* self, f32* out)
{
    *out = self->soundParams ? self->soundParams->nearRange : 300.0f;
}

// Sets the volume the object's sound starts at.
void SetObjectSoundVolume(PlacedObject* self, f32 volume)
{
    EnsureSoundParams(self);
    self->soundParams->baseVolume = volume;
}

// Sets the strength of the Doppler effect on the object's sound.
void SetObjectSoundDopplerScale(PlacedObject* self, f32 scale)
{
    EnsureSoundParams(self);
    self->soundParams->dopplerScale = scale;
}

// The strength of the Doppler effect on the object's sound.
void GetObjectSoundDopplerScale(PlacedObject* self, f32* out)
{
    *out = self->soundParams ? self->soundParams->dopplerScale : 0.0f;
}

// Changes the volume of the object's sound while it plays.
void SetObjectPlayingSoundVolume(PlacedObject* self, f32 volume)
{
    if (self->soundParams && self->soundParams->sound) {
        SetSoundVolume(self->soundParams->sound, volume);
    }
}

// The volume the object's sound starts at.
void GetObjectSoundVolume(PlacedObject* self, f32* out)
{
    *out = self->soundParams ? self->soundParams->baseVolume : 1.0f;
}

// Sets the pitch the object's sound starts at.
void SetObjectSoundPitch(PlacedObject* self, f32 pitch)
{
    EnsureSoundParams(self);
    self->soundParams->pitch = pitch;
}

// Changes the pitch of the object's sound while it plays.
void SetObjectPlayingSoundPitch(PlacedObject* self, f32 pitch)
{
    if (self->soundParams && self->soundParams->sound) {
        SetSoundPitch(self->soundParams->sound, pitch);
    }
}

// The pitch the object's sound starts at.
void GetObjectSoundPitch(PlacedObject* self, f32* out)
{
    *out = self->soundParams ? self->soundParams->pitch : 0.0f;
}

// The shortest and longest time between two plays of the object's sound, -1 for none.
void GetObjectSoundInterval(PlacedObject* self, ValueRange* out)
{
    SoundParams* record = self->soundParams;
    if (record) {
        *out = record->interval;
    } else {
        out->lo = -1.0f;
        out->hi = -1.0f;
    }
}

// Starts a sound on the object in place of the one it was playing.
void PlayObjectSound(PlacedObject* self, s32 soundId, ValueRange* interval, f32 farRange, f32 nearRange, f32 volume)
{
    EnsureSoundParams(self);
    self->soundParams->soundId = soundId;
    self->soundParams->farRange = farRange;
    self->soundParams->nearRange = nearRange;
    self->soundParams->baseVolume = volume;
    self->soundParams->interval = *interval;
    EndPlayingSound(self->soundParams->sound, 0);
    StartOwnSound(self);
}

// Stops the object's sound.
void StopObjectSound(PlacedObject* self)
{
    if (self->soundParams) {
        EndPlayingSound(self->soundParams->sound, 0);
    }
}

// Gives the object an outline pulse, a copy of the default preset, if it has none.
void EnsureOutlinePulse(PlacedObject* self)
{
    if (!self->outlinePulse) {
        self->outlinePulse = (OutlinePulse*)AllocateFrontMemory(sizeof(OutlinePulse));
        *self->outlinePulse = g_outlinePulsePresets[OUTLINE_PULSE_PRESET_DEFAULT];
        self->outlinePulse->preset = -1;
    }
}

// Sets the object's outline pulse to a preset (-1 keeps its own values).
void SetOutlinePulsePreset(PlacedObject* self, s32 preset)
{
    EnsureOutlinePulse(self);
    self->outlinePulse->preset = preset;
    OutlinePulse* pulse = self->outlinePulse;
    if (pulse->preset != -1) {
        *pulse = g_outlinePulsePresets[pulse->preset];
    }
}

// The preset of the object's outline pulse, or -1.
void GetOutlinePulsePreset(PlacedObject* self, s32* out)
{
    *out = self->outlinePulse ? self->outlinePulse->preset : -1;
}

// Sets the color at the top of the outline's pulse.
void SetOutlinePulseHighColor(PlacedObject* self, Vec4* hsv)
{
    EnsureOutlinePulse(self);
    self->outlinePulse->highColor = *hsv;
}

// The color at the top of the outline's pulse.
void GetOutlinePulseHighColor(PlacedObject* self, Vec4* out)
{
    *out = *(self->outlinePulse ? &self->outlinePulse->highColor : &g_zeroVector);
}

// Sets the color at the bottom of the outline's pulse.
void SetOutlinePulseLowColor(PlacedObject* self, Vec4* hsv)
{
    EnsureOutlinePulse(self);
    self->outlinePulse->lowColor = *hsv;
}

// The color at the bottom of the outline's pulse.
void GetOutlinePulseLowColor(PlacedObject* self, Vec4* out)
{
    *out = *(self->outlinePulse ? &self->outlinePulse->lowColor : &g_zeroVector);
}

// Sets the period of the outline's pulse, in seconds.
void SetOutlinePulsePeriod(PlacedObject* self, f32 period)
{
    EnsureOutlinePulse(self);
    self->outlinePulse->period = period;
}

// The period of the outline's pulse, in seconds; 0 when there is none.
void GetOutlinePulsePeriod(PlacedObject* self, f32* out)
{
    *out = self->outlinePulse ? self->outlinePulse->period : 0.0f;
}

// Sets what Sly's cane, dive and jump attack do to the object (ObjectEventFlag bits). The functions
// below set and get the flags of one kind of attack.
void SetMeleeEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE] = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE] =
        self->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK] = flags;
}

// What Sly's melee attacks do to the object, as its cane flags say.
void GetMeleeEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE];
}

void SetCaneEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE] = flags;
}

void GetCaneEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE];
}

void SetDiveEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE] = flags;
}

void GetDiveEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE];
}

void SetJumpAttackEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK] = flags;
}

void GetJumpAttackEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK];
}

void SetProjectileEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE] = flags;
}

void GetProjectileEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE];
}

void SetDiveLandingEventFlags(PlacedObject* self, s32 flags)
{
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE_LANDING] = flags;
}

void GetDiveLandingEventFlags(PlacedObject* self, s32* out)
{
    *out = self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE_LANDING];
}

// A placed object takes any event that does something.
s32 HasObjectEventFlags(PlacedObject* self, ObjectEvent* event)
{
    return event->eventFlags != 0;
}

// Sets a pose source's morph mode; true when it changed.
static inline s32 SetMorphMode(PoseSource* source, s32 mode)
{
    s32 previous = source->morphMode;
    source->morphMode = mode;
    return previous != mode;
}

// Moves the model's morph weights to the preset of a key, or lets go of them for -1. The pose source that
// gives the presets is made on first use.
void SelectMorphPreset(PlacedObject* self, s32 key)
{
    s32 changed = 0;
    if (key == -1) {
        if (self->morphPresetSource) {
            changed = SetMorphMode(self->morphPresetSource, POSE_SOURCE_MODE_UNSET);
        }
    } else {
        s32 i = 0;
        while (i < self->morphPresetCount && self->morphPresets[i].key != key) {
            i++;
        }
        if (i < self->morphPresetCount) {
            if (!self->morphPresetSource) {
                self->morphPresetSource = (LinkedPoseSource*)CreatePoseSource(self->world, self, &g_linkedPoseSourceMethods);
                InsertPoseSource(self, self->morphPresetSource);
            }
            changed = SetMorphMode(self->morphPresetSource, POSE_SOURCE_MODE_RAMP);
            self->morphPresetSource->morphWeightCount = &self->model.morphWeightCount;
            self->morphPresetSource->morphWeights = self->morphPresets[i].values;
        }
    }
    if (changed) {
        self->descriptor()->chooseActivePoseSources(self);
    }
}

// Adds the object to the camera's tracked objects while it is attached, or removes it.
void SetObjectCameraTracked(PlacedObject* self, s32 tracked)
{
    if (!tracked == !self->cameraTracked) {
        return;
    }
    self->cameraTracked = tracked;
    if (!IsObjectAttached(self)) {
        return;
    }
    if (tracked) {
        AddCameraTrackedObject(g_camera, self);
    } else {
        RemoveCameraTrackedObject(g_camera, self);
    }
}

// Sets whether the object runs on the frame-step clock. An attached root is taken out of the world
// and put back, as the world keeps those in a list of their own.
void SetPlacedObjectFrameStepClock(PlacedObject* self, s32 on)
{
    if (!on == !self->frameStepClock) {
        return;
    }
    if (IsObjectAttached(self) && !self->parent) {
        self->desc->removeFromParent(self);
        self->frameStepClock = on;
        self->desc->addToParent(self);
    } else {
        self->frameStepClock = on;
    }
}

// Hides the object from its parent's draw pass, or shows it again.
void SetPlacedObjectHidden(PlacedObject* self, s32 hidden)
{
    if (hidden) {
        self->flags |= PLACED_FLAG_HIDDEN;
    } else {
        self->flags &= ~PLACED_FLAG_HIDDEN;
    }
}

// The object's hidden property.
void GetPlacedObjectHidden(PlacedObject* self, s32* out)
{
    if (self->flags & PLACED_FLAG_HIDDEN) {
        *out = 1;
    } else {
        *out = 0;
    }
}

// Makes the object follow one object's position and another's rotation (the parent for none),
// keeping its world pose.
// Bug: both targets share one field, so they work only when equal or when one is the parent, and a target
// that is the parent clears every flag but its own (& where & ~ was meant).
void SetFollowObjects(PlacedObject* self, PlacedObject* positionTarget, PlacedObject* rotationTarget)
{
    if (positionTarget == self->parent || rotationTarget == self->parent || positionTarget == rotationTarget) {
        if ((positionTarget || rotationTarget) && !self->linkRecord) {
            self->linkRecord = (LinkRecord*)AllocateZeroedFrontMemory(sizeof(LinkRecord));
        }
        LinkRecord* record = self->linkRecord;
        if (positionTarget != self->parent) {
            record->followed = positionTarget;
            record->flags |= LINK_FOLLOW_POSITION;
        } else {
            record->flags &= LINK_FOLLOW_POSITION;
        }
        if (rotationTarget != self->parent) {
            record->followed = rotationTarget;
            record->flags |= LINK_FOLLOW_ROTATION;
        } else {
            record->flags &= LINK_FOLLOW_ROTATION;
        }
        TransformPointBetweenFrames(NULL, positionTarget, &self->worldPos, &self->pos);
        TransformRotationBetweenFrames(NULL, rotationTarget, &self->worldRot, &self->rot);
    }
}

#define CODE_CHECKSUM_START (CODE_START_ADDRESS + 0x18) // the first address checksummed
#define CODE_CHECKSUM_WORDS_PER_FRAME 64

// Starts the checksum of the game's code (g_codeChecksumLength bytes of it) and builds its CRC table.
void InitCodeChecksum(CodeChecksum* self)
{
    InitPlacedObject(self);
    self->cursor = (u32*)CODE_CHECKSUM_START;
    self->remaining = (s32)g_codeChecksumLength;
    self->crc = CRC32_INITIAL;
    // The table entry of each byte value: its CRC after eight shifts
    for (s32 byte = 0; byte < CODE_CHECKSUM_TABLE_COUNT; byte++) {
        u32 crc = byte;
        for (s32 bit = 0; bit < 8; bit++) {
            if (crc & 1) {
                crc = (crc >> 1) ^ CRC32_POLYNOMIAL;
            } else {
                crc >>= 1;
            }
        }
        self->table[byte] = crc;
    }
}

// Adds more of the game's code to the checksum, a few words each frame. The range ends on the word that
// brings the CRC to 0, so any other result means the code was changed: the script is told.
void UpdateCodeChecksum(CodeChecksum* self, f32 dt)
{
    if (self->remaining) {
        s32 bytesLeft = self->remaining;
        u32* cursor = self->cursor;
        u32 crc = self->crc;
        const u8* table = (const u8*)self->table;
        s32 words = 0;
        // A byte at a time through the table, the low byte first
        while (bytesLeft > 0) {
            u32 word = *cursor;
            words++;
            bytesLeft -= sizeof(word);
            crc = Crc32AddByte(table, crc, word);
            crc = Crc32AddByte(table, crc, word >> 8);
            crc = Crc32AddByte(table, crc, word >> 16);
            crc = Crc32AddByte(table, crc, word >> 24);
            cursor++;
            if (words >= CODE_CHECKSUM_WORDS_PER_FRAME) {
                break;
            }
        }
        self->cursor = cursor;
        self->crc = crc;
        self->remaining = bytesLeft;
        // Done: a CRC other than 0 means the code was changed
        if (!bytesLeft && crc) {
            g_checksumMismatch[0] = 1;
            TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
        }
    }
}

// The file has nothing to set up at startup.
void InitPlacedObjectModule(void) {}

// Sets an animation up, its speed the same at every assist level.
void InitAnimation(Animation* self)
{
    InitObject(self);
    SetListLinkOffset(&self->players, offsetof(AnimationPlayer, animNext));
    f32* curve = self->assistSpeedCurve.c;
    curve[0] = 1.0f;
    curve[1] = 0.0f;
    curve[2] = 0.0f;
    self->assistSpeedMin = 0.0f;
    self->assistSpeedMax = 1.0f;
    self->assistSpeed = 1.0f;
}

// Reads an animation from the level data (docs/DISC.md, "Animations"): its subject, length and
// search roots, its tracks with their curves, its events and its properties. The track of the
// subject's own movement goes last, past the counted ones (rootMotionTrack).
void LoadAnimation(Animation* self, BufferedStream* stream)
{
    AnimationTrack* rootMotionTrack = NULL;
    // The subject's id, the length and the ids of the search roots
    self->subjectId = ReadStreamS16(stream);
    self->length = (f32)ReadStreamS16(stream) * ANIMATION_SECONDS_PER_TICK;
    self->searchRootCount = ReadStreamU16(stream);
    self->searchRootIds = (s32*)AllocateFrontMemory(self->searchRootCount * sizeof(s32));
    for (s32 i = 0; i < self->searchRootCount; i++) {
        self->searchRootIds[i] = ReadStreamS16(stream);
    }
    // Each track: its target and the curves its flags say it has, each its kind and then its keys
    self->trackCount = ReadStreamS8(stream);
    self->tracks = (AnimationTrack*)AllocateZeroedFrontMemory(self->trackCount * sizeof(AnimationTrack));
    for (s32 i = 0; i < self->trackCount; i++) {
        AnimationTrack* track = &self->tracks[i];
        track->targetId = ReadStreamS16(stream);
        s32 flags = ReadStreamS8(stream);
        if (flags & TRACK_STREAM_POSITION) {
            track->pos = CreatePositionCurve(ReadStreamS8(stream));
            if (track->pos->vt->read) {
                track->pos->vt->read(track->pos, stream);
            }
        }
        if (flags & TRACK_STREAM_ROTATION) {
            track->rot = CreateRotationCurve(ReadStreamS8(stream));
            if (track->rot->vt->read) {
                track->rot->vt->read(track->rot, stream);
            }
        }
        if (flags & TRACK_STREAM_SCALE) {
            track->scale = CreateScaleCurve(ReadStreamS8(stream));
            if (track->scale->vt->read) {
                track->scale->vt->read(track->scale, stream);
            }
        }
        if (flags & TRACK_STREAM_CHAIN_TWIST) {
            track->chainTwist = CreateScalarCurve(ReadStreamS8(stream));
            if (track->chainTwist->vt->read) {
                track->chainTwist->vt->read(track->chainTwist, stream);
            }
        }
        if (flags & TRACK_STREAM_MORPHS) {
            // A curve of weights for each morph; kind -1 leaves a morph without one
            track->morphCount = ReadStreamU8(stream);
            track->morphs = (ScalarCurve**)AllocateZeroedFrontMemory(track->morphCount * sizeof(ScalarCurve*));
            for (s32 j = 0; j < track->morphCount; j++) {
                s32 kind = ReadStreamS8(stream);
                if (kind != -1) {
                    track->morphs[j] = CreateScalarCurve(kind);
                    if (track->morphs[j]->vt->read) {
                        track->morphs[j]->vt->read(track->morphs[j], stream);
                    }
                }
            }
        }
        if (flags & TRACK_STREAM_ROOT_MOTION) {
            rootMotionTrack = track;
        }
    }
    if (rootMotionTrack) {
        MakeRootMotionTrack(self, rootMotionTrack);
    }
    // The start, timed and end events, then the property records
    ReadAnimationEvents(self, stream, 0, &self->startEventCount, &self->startEvents);
    ReadAnimationEvents(self, stream, 1, &self->timedEventCount, &self->timedEvents);
    ReadAnimationEvents(self, stream, 0, &self->endEventCount, &self->endEvents);
    ReadPropertyRecords(self, stream);
}

// Reads one of an animation's event lists: a count, then for each event its kind, its time in a
// timed list, and the values its kind takes. Sounds at the same time are merged into one choice.
void ReadAnimationEvents(Animation* self, BufferedStream* stream, s32 timed, s32* count, AnimEvent** out)
{
    *count = ReadStreamS8(stream);
    *out = (AnimEvent*)AllocateZeroedFrontMemory(*count * sizeof(AnimEvent));
    for (s32 i = 0; i < *count; i++) {
        AnimEvent* event = &(*out)[i];
        // Each event: its kind, its time when the list is timed, and its kind's arguments
        event->kind = ReadStreamS8(stream);
        if (timed) {
            event->time.f = (f32)ReadStreamS16(stream) * ANIMATION_SECONDS_PER_TICK;
        }
        switch (event->kind) {
        case ANIM_EVENT_START_VOICE:
        case ANIM_EVENT_QUEUE_MOVIE:
            ReadOptionalDiscFileKey(stream, &event->firstArg.fileKey);
            break;
        case ANIM_EVENT_PLAY_SOUND: {
            SoundChoice choice;
            s32 merged = 0;
            // A sound: its id joins the nearest earlier sound event at the same time and this
            // event is dropped (dropped too, without its id, when that one already holds six)
            choice.ids[0] = ReadStreamS16(stream);
            choice.targetId = ReadStreamS16(stream);
            choice.nearRange = ReadStreamS32(stream);
            choice.farRange = ReadStreamS32(stream);
            choice.baseVolume = ReadStreamFloat(stream);
            choice.pitch = ReadStreamFloat(stream);
            choice.dopplerScale = ReadStreamFloat(stream);
            choice.count = 1;
            choice.lastIndex = 0;
            // Search back for that earlier event
            // Bug: the time is read before j is tested, so a search that runs off the start of the list reads just
            // ahead of it. It ends there either way, so this does no harm.
            for (s32 j = i - 1;; j--) {
                AnimEvent* earlier = &(*out)[j];
                if (earlier->time.f != event->time.f || j < 0) {
                    break;
                }
                if (earlier->kind != ANIM_EVENT_PLAY_SOUND) {
                    continue;
                }
                // Drop this event: the next one is read into its slot
                (*count)--;
                i--;
                merged = 1;
                SoundChoice* joined = earlier->firstArg.sound;
                if (joined->count >= SOUND_CHOICE_ID_CAPACITY) {
                    break; // full: the id is lost
                }
                joined->ids[joined->count++] = choice.ids[0];
                break;
            }
            if (!merged) {
                event->firstArg.sound = (SoundChoice*)AllocateFrontMemory(sizeof(SoundChoice));
                *event->firstArg.sound = choice;
            }
            break;
        }
        case ANIM_EVENT_SET_TIME_AND_SPEED:
        case ANIM_EVENT_SET_TIME_AND_SPEED_ALT:
            event->firstArg.f = (f32)ReadStreamS16(stream) * ANIMATION_SECONDS_PER_TICK;
            event->secondArg.f = ReadStreamFloat(stream);
            break;
        case ANIM_EVENT_SCRIPTED_ON:
        case ANIM_EVENT_SCRIPTED_OFF:
            event->firstArg.i = ReadStreamS16(stream);
            event->secondArg.i = ReadStreamU8(stream);
            break;
        case ANIM_EVENT_SET_COLLIDER_ANCHORS:
            event->firstArg.i = ReadStreamS16(stream);
            event->secondArg.h.lo = ReadStreamS8(stream);
            event->secondArg.h.hi = ReadStreamS8(stream);
            break;
        case ANIM_EVENT_DRIVE_POSITION:
        case ANIM_EVENT_DRIVE_ROTATION:
            event->firstArg.drive = (EventDrive*)AllocateZeroedFrontMemory(sizeof(EventDrive));
            event->firstArg.drive->objectId = ReadStreamS16(stream);
            event->firstArg.drive->nearDistance = ReadStreamFloat(stream);
            event->firstArg.drive->farDistance = ReadStreamFloat(stream);
            break;
        case ANIM_EVENT_SCREEN_FADE:
        case ANIM_EVENT_FADE_SKIP:
            event->firstArg.h.lo = ReadStreamS16(stream);
            event->secondArg.fade = (FadeRequest*)AllocateZeroedFrontMemory(sizeof(FadeRequest));
            // A fade that loads a level: the point to arrive at there, then the level's key
            event->secondArg.fade->kind = FADE_REQUEST_KIND_LOAD_LEVEL;
            event->secondArg.fade->arrivalPointId = ReadStreamS16(stream);
            event->secondArg.fade->arrivalScopeId = OBJECT_ID_NONE;
            event->secondArg.fade->flags = 0;
            event->secondArg.fade->key = (DiscFileKey*)AllocateZeroedFrontMemory(sizeof(DiscFileKey));
            ReadStreamBytes(stream, sizeof(DiscFileKey), (DiscFileKey*)event->secondArg.fade->key);
            break;
        case ANIM_EVENT_LEVEL_EXIT:
            event->firstArg.i = ReadStreamU8(stream);
            event->secondArg.i = ReadStreamS16(stream);
            break;
        case ANIM_EVENT_START_ANIMATION:
            event->firstArg.animation = (EventAnimationStart*)AllocateZeroedFrontMemory(sizeof(EventAnimationStart));
            event->firstArg.animation->animationId = ReadStreamS16(stream);
            event->firstArg.animation->objectId = ReadStreamS16(stream);
            event->firstArg.animation->startTime = ReadStreamFloat(stream);
            event->firstArg.animation->speed = ReadStreamFloat(stream);
            break;
        case ANIM_EVENT_VIBRATION:
            event->firstArg.h.lo = ReadStreamS16(stream);
            event->firstArg.h.hi = ReadStreamS16(stream);
            break;
#ifdef VERSION_EU
        case ANIM_EVENT_NOTIFY_OBJECT:
            event->firstArg.i = ReadStreamS16(stream);
            event->secondArg.i = ReadStreamS16(stream);
            break;
#endif
        case ANIM_EVENT_TRIGGER_STEP_SEQUENCE:
        case ANIM_EVENT_PUSH_CAMERA_CONTROLLER:
        case ANIM_EVENT_REMOVE_CAMERA_CONTROLLER:
        case ANIM_EVENT_SELF_DRIVEN_ON:
        case ANIM_EVENT_SELF_DRIVEN_OFF:
        case ANIM_EVENT_UNDRIVE_POSITION:
        case ANIM_EVENT_UNDRIVE_ROTATION:
        case ANIM_EVENT_SCALE_ON:
        case ANIM_EVENT_SCALE_OFF:
        case ANIM_EVENT_MORPHS_ON:
        case ANIM_EVENT_MORPHS_OFF:
        case ANIM_EVENT_APPLY_TRACK_POSITION:
        case ANIM_EVENT_APPLY_TRACK_ROTATION:
        case ANIM_EVENT_MARKER:
        case ANIM_EVENT_OBJECT_CALLBACK:
        case ANIM_EVENT_BIND_PLAYER_COMMANDS:
            event->firstArg.i = ReadStreamS16(stream);
            break;
        case ANIM_EVENT_SCRIPT_EVENT:
            event->firstArg.i = ReadStreamU16(stream);
            break;
#ifndef VERSION_EU
        case ANIM_EVENT_NOTIFY_OBJECT:
#endif
        case ANIM_EVENT_SELECT_MORPH_PRESET:
#ifdef VERSION_EU
            event->firstArg.i = ReadStreamS16(stream);
            event->secondArg.i = ReadStreamS16(stream);
            break;
#endif
        case ANIM_EVENT_DESTROY_STATE_WALKER:
            event->firstArg.i = ReadStreamS16(stream);
            event->secondArg.i = ReadStreamS16(stream);
            break;
        case ANIM_EVENT_SEND_SPAWN_MESSAGE:
            event->firstArg.spawn = (EventSpawnMessage*)AllocateZeroedFrontMemory(sizeof(EventSpawnMessage));
            event->firstArg.spawn->spawnerId = ReadStreamS16(stream);
            event->firstArg.spawn->targetId = ReadStreamS16(stream);
            event->firstArg.spawn->linkedObjectId = ReadStreamS16(stream);
            event->firstArg.spawn->scale = ReadStreamFloat(stream);
            break;
        case ANIM_EVENT_SHOW_OBJECT:
        case ANIM_EVENT_HIDE_OBJECT:
            event->firstArg.i = ReadStreamS16(stream);
            event->secondArg.f = ReadStreamFloat(stream);
            break;
        case ANIM_EVENT_CREATE_STATE_WALKER:
        case ANIM_EVENT_SHOW_CREDITS:
            event->firstArg.h.lo = ReadStreamS16(stream);
            event->firstArg.h.hi = ReadStreamS16(stream);
            event->secondArg.h.lo = ReadStreamS16(stream);
            break;
        case ANIM_EVENT_POST_CREDIT_LINE:
            event->firstArg.h.lo = ReadStreamS16(stream);
            event->firstArg.h.hi = ReadStreamS16(stream);
#ifdef VERSION_EU
            // The caption's text id
            event->secondArg.i = ReadStreamS16(stream);
#else
            ReadStreamString(stream, (u8**)&event->secondArg.caption);
#endif
            break;
        case ANIM_EVENT_SET_SPEED:
        case ANIM_EVENT_START_TIMER:
        case ANIM_EVENT_SET_WORLD_BRIGHTNESS:
        case ANIM_EVENT_SET_WORLD_BRIGHTNESS_TARGET:
            event->firstArg.f = ReadStreamFloat(stream);
            break;
        }
    }
}

// Copies an animation.
void CopyAnimation(Animation* self, Animation* src)
{
    CopyObjectData(self, src);
}

// Starts an animation: works out its players' speed factor for the level's assist level (which
// rises as the player fails), and plays it on its subject if it starts by itself.
void StartAnimation(Animation* self)
{
    StartObject(self);
    f32 speed = self->assistSpeedCurve.Eval(g_currentLevel->assistLevel);
    self->assistSpeed = ClampBetween(speed, self->assistSpeedMin, self->assistSpeedMax);
    if (self->autoStart) {
        AppendQueuedCallOnce(self->world, (QueuedCallFn)PlayAutoStartAnimation, self, 0, 0);
    }
}

// Plays an animation that starts by itself on its subject, if it has one, attached or not.
void PlayAutoStartAnimation(Animation* self)
{
    AnimationPlayer* player;
    BaseObject* object;
    if (self->subjectId != OBJECT_ID_NONE) {
        object = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->subjectId, self);
        if (!object) {
            object = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->subjectId, self);
        }
    } else {
        object = NULL;
    }
    CreateAnimationPlayerForObject(self, object, 0.0f, 1.0f, 0, &player);
}

// TrackPoseSource with its mode bytes as bitfields, as CreateAnimationPlayer sets them.
struct TrackPoseSourceBits {
    const PoseSourceMethods* vt;
    PlacedObject* owner;
    PoseSourceLink link;
    s32 positionMode : 8;
    s32 rotationMode : 8;
    s32 scaleMode : 8;
    s32 morphMode : 8;
    s32 key;
    f32 endTime;
    AnimationPlayer* player;
    TrackPoseSourceLink playerLink;
    s32 trackIndex;
};

// Plays an animation for object from startTime. Each track drives the object bound to its target's
// id, else the nearest of that id to object (or to the animation), else one below the animation's
// search roots, else one out of the tree. The start events run at once.
void CreateAnimationPlayer(Animation* self, BaseObject* object, s32 bindingCount, TargetBinding* bindings, s32 flags,
                           AnimationPlayer** out, f32 startTime, f32 speed)
{
    World* world = self->world;
    AnimationPlayer* player = NewAnimationPlayer(world);
    if (out) {
        *out = player;
    }
    player->time = startTime;
    player->anim = self;
    player->object = object;
    player->speedScale = self->speedScale;
    SetAnimationPlayerSpeed(player, speed);
    AppendToList(&self->players, player);
    if (self->frameStepClock) {
        AppendToList(&world->stepClockAnimationPlayers, player);
    } else {
        AppendToList(&world->animationPlayers, player);
    }
    // The search roots, looked up around object (or the animation)
    PushBackMemoryMark();
    BaseObject* scope = object ? object : self;
    PlacedObject** searchRoots = (PlacedObject**)AllocateBackMemory(self->searchRootCount * sizeof(PlacedObject*));
    s32 i;
    for (i = 0; i < self->searchRootCount; i++) {
        searchRoots[i] = (PlacedObject*)FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, self->searchRootIds[i], scope);
    }
    // Each track, the root motion track too: its target, from the bindings, by id around scope, under
    // each search root, or out of the tree
    s32 count = self->trackCount + (self->rootMotionTrack != NULL);
    for (s32 k = 0; k < count; k++) {
        AnimationTrack* track = &self->tracks[k];
        s32 key = track->targetId;
        PlacedObject* target;
        s32 j;
        for (j = 0; j < bindingCount; j++) {
            if (key == bindings[j].key) {
                target = bindings[j].object;
                goto found;
            }
        }
        target = (PlacedObject*)FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, key, scope);
        if (!target) {
            for (i = 0; i < self->searchRootCount; i++) {
                target = (PlacedObject*)FindFirstObjectById(world, OBJECT_SEARCH_DESCENDANTS, key, searchRoots[i]);
                if (target) {
                    break;
                }
            }
            if (!target) {
                target = (PlacedObject*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, key, scope);
                if (!target) {
                    continue;
                }
            }
        }
    found:
        // A pose source by which the track poses the target; the root motion track gives only scale and
        // morphs, and needs none without them
        TrackPoseSourceBits* follower = (TrackPoseSourceBits*)CreateTrackPoseSource(target);
        follower->trackIndex = k;
        follower->player = player;
        follower->key = self->sortKey;
        if (k >= self->trackCount) {
            if (!track->scale && !track->morphs) {
                PushFreeSlot(&self->world->poseSourcePool, follower);
                continue;
            }
        } else {
            if (flags & ANIMATION_PLAYER_FOLLOW_CURVES) {
                follower->positionMode = follower->rotationMode = POSE_SOURCE_MODE_RAMP;
            } else {
                ChoosePoseSourceModes((PoseSource*)follower);
            }
            if (!track->pos) {
                follower->positionMode = POSE_SOURCE_MODE_UNSET;
            }
            if (!track->rot && !track->chainTwist) {
                follower->rotationMode = POSE_SOURCE_MODE_UNSET;
            }
        }
        if (track->scale) {
            follower->scaleMode = POSE_SOURCE_MODE_SNAP;
        }
        if (track->morphs) {
            follower->morphMode = POSE_SOURCE_MODE_SNAP;
        }
        AppendToList(&player->followers, follower);
        InsertPoseSource(target, (PoseSource*)follower);
        // Each target's root goes once into the player's roots
        PlacedObject* root = target->root;
        if (!root) {
            root = target;
            while (root->parent) {
                root = root->parent;
            }
        }
        if (!(root->flags & PLACED_FLAG_ROOT_TAKEN) && (u32)player->roots.count < ANIMATION_PLAYER_ROOT_CAPACITY) {
            root->flags |= PLACED_FLAG_ROOT_TAKEN;
            player->roots.objects[player->roots.count++] = root;
        }
    }
    PopBackMemoryMark();
    // The roots start and freeze together from now on; then the start events
    for (s32 j = 0; j < player->roots.count; j++) {
        player->roots.objects[j]->flags &= ~PLACED_FLAG_ROOT_TAKEN;
    }
    RegisterActivationGroup(world, &player->roots);
    if (self->padSelect) {
        SetAnimationPlayerPadSelect(player, 1);
    }
    s32 stopRequested = 0;
    for (s32 e = 0; e < self->startEventCount; e++) {
        RunAnimationEvent(player, &self->startEvents[e], &stopRequested);
    }
    ApplyAnimationPlayerPoseSources(player, flags & ANIMATION_PLAYER_FORCE_POSES);
    if (flags & ANIMATION_PLAYER_SEEK_EVENTS) {
        RunSeekAnimationEvents(player, self, &stopRequested);
    } else {
        SeekAnimationEventCursor(player);
    }
    AnimationPlayer** arg = &player;
    TriggerScriptEvent(self, SCRIPT_EVENT_ANIMATION_STARTED, 1, &arg);
}

// Plays an animation for object, its tracks' targets found by id; the player goes to *out.
void CreateAnimationPlayerForObject(Animation* self, BaseObject* object, f32 startTime, f32 speed, s32 flags,
                                    AnimationPlayer** out)
{
    CreateAnimationPlayer(self, object, 0, NULL, flags, out, startTime, speed);
}

// CreateAnimationPlayerForObject returning the player.
AnimationPlayer* NewAnimationPlayerForObject(Animation* self, BaseObject* object, f32 startTime, f32 speed, s32 flags)
{
    AnimationPlayer* player;
    CreateAnimationPlayer(self, object, 0, NULL, flags, &player, startTime, speed);
    return player;
}

// The animation's player that was started for object, or null.
AnimationPlayer* FindAnimationPlayerForObject(Animation* self, BaseObject* object)
{
    ListFrame frame;
    for (AnimationPlayer* player = (AnimationPlayer*)self->players.head; player; player = player->animNext) {
        if (player->object == object) {
            return player;
        }
    }
    return NULL;
}

// Seeks the animation's player for object, started first if there is none; the player goes to *out
// unless that is null.
void FindOrCreateAnimationPlayerAndSeek(Animation* self, BaseObject* object, s32 seekMode, s32 flags, AnimationPlayer** out,
                                        f32 time, f32 speed)
{
    AnimationPlayer* found;
    AnimationPlayer** player = out ? out : &found;
    found = FindAnimationPlayerForObject(self, object);
    if (found) {
        *player = found;
    } else {
        CreateAnimationPlayerForObject(self, object, 0.0f, 1.0f, flags, player);
    }
    SeekAnimationPlayer(*player, seekMode, time, speed);
}

// FindOrCreateAnimationPlayerAndSeek returning the player.
AnimationPlayer* FindOrCreateSeekedAnimationPlayer(Animation* self, BaseObject* object, s32 seekMode, s32 flags, f32 time,
                                                   f32 speed)
{
    AnimationPlayer* player;
    FindOrCreateAnimationPlayerAndSeek(self, object, seekMode, flags, &player, time, speed);
    return player;
}

// Stops the player in *out, if any, and starts one of anim, if any, in its place.
void ReplaceAnimationPlayer(Animation* anim, BaseObject* object, s32 flags, AnimationPlayer** out, f32 startTime, f32 speed)
{
    if (*out) {
        StopAnimationPlayer(*out);
        *out = NULL;
    }
    if (anim) {
        CreateAnimationPlayerForObject(anim, object, startTime, speed, flags, out);
    }
}

// Whether the animation fades the screen.
s32 HasAnimationScreenFade(Animation* self)
{
    for (s32 i = 0; i < self->timedEventCount; i++) {
        if (self->timedEvents[i].kind == ANIM_EVENT_SCREEN_FADE) {
            return 1;
        }
    }
    return 0;
}

// The time at which the path the animation gives owner is nearest to a point: sampled every tenth
// of its length (at least 0.5 s), then refined. For an owner whose track has no position curve it is time 0,
// at the owner's position.
// Bug: an owner without a counted track, such as one moved by the root motion track, is read through a null track.
void FindNearestAnimationPathTime(Animation* self, PlacedObject* owner, f32 start, Vec4* point, f32* outT, Vec4* outPos,
                                  Vec4* outDir)
{
    Vec4 sampled;
    f32 limit = self->length;
    f32 step = MaxF(limit * 0.1f, 0.5f);
    // Without a position curve the owner stays where it is
    AnimationTrack* track = FindAnimationTrackForObject(self, owner);
    if (!track->pos) {
        if (outT) {
            *outT = 0.0f;
        }
        if (outPos) {
            *outPos = owner->pos;
        }
        if (outDir) {
            *outDir = g_zeroVector;
        }
        return;
    }
    // The best of start and of a sample every step from 0 to the length
    track->pos->vt->evaluate(track->pos, owner, start, 1.0f, 0, &sampled, NULL);
    f32 bestT = start;
    f32 t = 0.0f;
    u128 startOffset = Vu0::Sub(Vu0::Q(sampled), Vu0::Q(*point));
    f32 best = Vu0::ToFloat(Vu0::Dot(startOffset, startOffset));
    while (t < limit) {
        track->pos->vt->evaluate(track->pos, owner, t, 1.0f, 0, &sampled, NULL);
        u128 offset = Vu0::Sub(Vu0::Q(sampled), Vu0::Q(*point));
        f32 dist = Vu0::ToFloat(Vu0::Dot(offset, offset));
        if (dist < best) {
            best = dist;
            bestT = t;
        }
        t = MinF(limit, t + step);
    }
    RefineNearestAnimationPathTime(self->length, F32_MAX, track, owner, point, bestT, outT, outPos, outDir);
}

// The animation's first marker event with the key, or null.
AnimEvent* FindAnimationMarkerEvent(Animation* self, s32 key)
{
    s32 i;
    AnimEvent* event;
    for (i = 0; i < self->startEventCount; i++) {
        event = &self->startEvents[i];
        if (event->kind == ANIM_EVENT_MARKER && event->firstArg.i == key) {
            return event;
        }
    }
    for (i = 0; i < self->timedEventCount; i++) {
        event = &self->timedEvents[i];
        if (event->kind == ANIM_EVENT_MARKER && event->firstArg.i == key) {
            return event;
        }
    }
    for (i = 0; i < self->endEventCount; i++) {
        event = &self->endEvents[i];
        if (event->kind == ANIM_EVENT_MARKER && event->firstArg.i == key) {
            return event;
        }
    }
    return NULL;
}

// The time of the animation's marker with the key, or 0.
f32 GetAnimationMarkerTime(Animation* self, s32 key)
{
    AnimEvent* marker = FindAnimationMarkerEvent(self, key);
    return marker ? marker->time.f : 0.0f;
}

// The track of the animation that poses the object, or null.
AnimationTrack* FindAnimationTrackForObject(Animation* self, BaseObject* object)
{
    for (s32 i = 0; i < self->trackCount; i++) {
        AnimationTrack* track = &self->tracks[i];
        if (MatchesObjectId(object, track->targetId)) {
            return track;
        }
    }
    return NULL;
}

// RotationCurveEvaluateFn with the time and scale right after the owner, as PositionCurveEvaluateFn has them.
typedef void (*PoseSampleFn)(void* curve, PlacedObject* owner, f32 time, f32 scale, s32 mode, Mat3* rot, Vec4* spin);

// AccumulateFrameChain with the poses an animation gives at time t, played at a speed: an object no track
// poses keeps its current one, and objects that follow another are left out.
void SampleAnimationFrameChain(Animation* self, f32 t, f32 speed, PlacedObject* object, PlacedObject* top, s32 depthCount,
                               Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin)
{
    typedef Vu0::Vec Vec;
    PlacedObject* chain[16];
    Vec4 framePos;
    Vec4 frameVel;
    Vec4 frameSpin;
    Mat3 frameRot;
    Vec4 localPos;
    Vec4 localVel;
    Vec4 localSpin;
    Mat3 localRot;
    Mat3 nextRot;
    f32 curveSpeed = speed * (self->speedScale * self->assistSpeed);
    // The chain from the object up to top, without the objects that follow others
    s32 depth = 0;
    while (object != top) {
        if (!object->linkRecord || !(object->linkRecord->flags & LINK_FOLLOWS_FRAME)) {
            chain[depth++] = object;
        }
        object = object->parent;
    }
    // The depths above the chain get top's own frame
    framePos = g_zeroVector;
    frameRot = g_identityMatrix;
    frameVel = g_zeroVector;
    frameSpin = g_zeroVector;
    while (depth < depthCount) {
        depthCount--;
        if (pos) {
            pos[depthCount] = framePos;
        }
        if (rot) {
            rot[depthCount] = frameRot;
        }
        if (vel) {
            vel[depthCount] = frameVel;
        }
        if (spin) {
            spin[depthCount] = frameSpin;
        }
    }
    // Then down the chain from top: each object's pose from its track (or its current one), composed
    // into the frame of the ones above
    for (depth--; depth >= 0; depth--) {
        object = chain[depth];
        AnimationTrack* track = FindAnimationTrackForObject(self, object);
        PositionCurve* positionCurve;
        RotationCurve* rotationCurve;
        if (track) {
            positionCurve = track->pos;
            rotationCurve = track->rot;
        } else {
            positionCurve = NULL;
            rotationCurve = NULL;
        }
        if (pos || vel) {
            if (positionCurve) {
                positionCurve->vt->evaluate(positionCurve, object, t, curveSpeed, 0, &localPos, &localVel);
            } else {
                localPos = object->pos;
                localVel = object->velocity;
            }
        }
        if (rotationCurve) {
            ((PoseSampleFn)rotationCurve->vt->evaluate)(rotationCurve, object, t, curveSpeed, 0, &localRot, &localSpin);
        } else {
            localRot = object->rot;
            localSpin = object->spin;
        }
        if (pos || vel) {
            Vec4 offset;
            Vu0::Q(offset) = Vu0::RotateXyz(frameRot, Vec::Of(localPos)).q;
            Vu0::Q(framePos) = Vu0::Add(Vec::Of(framePos), Vec::Of(offset)).q;
            if (vel) {
                Vec4 rotatedVel;
                Vec4 spinVel;
                Vu0::Q(rotatedVel) = Vu0::Rotate(frameRot, Vec::Of(localVel)).q;
                Vu0::Q(frameVel) = Vu0::Add(Vec::Of(frameVel), Vec::Of(rotatedVel)).q;
                Vu0::Q(spinVel) = Vu0::Cross(Vec::Of(frameSpin), Vec::Of(offset)).q;
                Vu0::Q(frameVel) = Vu0::Add(Vec::Of(frameVel), Vec::Of(spinVel)).q;
            }
        }
        if (spin || vel) {
            Vec4 rotatedSpin;
            Vu0::Q(rotatedSpin) = Vu0::Rotate(frameRot, Vec::Of(localSpin)).q;
            Vu0::Q(frameSpin) = Vu0::Add(Vec::Of(frameSpin), Vec::Of(rotatedSpin)).q;
        }
        // The object's rotation in top's frame
        nextRot = MulRotation(frameRot, localRot);
        frameRot = nextRot;
        if (depth < depthCount) {
            if (pos) {
                pos[depth] = framePos;
            }
            if (rot) {
                rot[depth] = frameRot;
            }
            if (vel) {
                vel[depth] = frameVel;
            }
            if (spin) {
                spin[depth] = frameSpin;
            }
        }
    }
}

// The objects the animation's object callback events name, looked up from scope: their number, and an
// array of them in back memory. Either output may be null.
void GatherAnimationEventObjects(Animation* self, BaseObject* scope, s32* outCount, BaseObject*** outObjects)
{
    s32 found = 0;
    s32 i;
    for (i = 0; i < self->timedEventCount; i++) {
        if (self->timedEvents[i].kind == ANIM_EVENT_OBJECT_CALLBACK) {
            found++;
        }
    }
    if (outCount) {
        *outCount = found;
    }
    // Then look each one's object up
    if (outObjects) {
        BaseObject** objects = (BaseObject**)AllocateBackMemory(found * sizeof(BaseObject*));
        *outObjects = objects;
        i = 0;
        if (i < self->timedEventCount) {
            BaseObject** out = objects;
            do {
                AnimEvent* event = &self->timedEvents[i];
                if (event->kind == ANIM_EVENT_OBJECT_CALLBACK) {
                    *out = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                               event->firstArg.i, scope);
                    out++;
                }
                i++;
            } while (i < self->timedEventCount);
        }
    }
}

// Moves a track past the animation's counted tracks, as its rootMotionTrack: players do not pose the
// object with it, and the object's own movement reads it.
void MakeRootMotionTrack(Animation* self, AnimationTrack* track)
{
    AnimationTrack moved = *track;
    s32 index = track - self->tracks;
    self->trackCount--;
    if (index < self->trackCount) {
        MoveMemory(track, track + 1, (self->trackCount - index) * sizeof(AnimationTrack));
    }
    track = &self->tracks[self->trackCount];
    *track = moved;
    self->rootMotionTrack = track;
}

// Makes the object's track the animation's rootMotionTrack, unless it has one.
void MakeObjectRootMotionTrack(Animation* self, BaseObject* owner)
{
    if (!self->rootMotionTrack) {
        AnimationTrack* track = FindAnimationTrackForObject(self, owner);
        if (track) {
            MakeRootMotionTrack(self, track);
        }
    }
}

// A blend animation is made by code, never loaded.
void SkipBlendAnimationLoad(BlendAnimation* self, BufferedStream* stream) {}

// A blend animation has no speed factor to work out and does not start by itself.
void SkipBlendAnimationStart() {}

// A blend animation is never copied.
void SkipBlendAnimationCopy(BlendAnimation* self, BlendAnimation* src) {}

// Takes an animation player from the world's pool.
AnimationPlayer* NewAnimationPlayer(World* world)
{
    AnimationPlayer* player = (AnimationPlayer*)PopZeroedFreeSlot(&world->animationPlayerPool);
    player->desc = &g_animationPlayerClass;
    SetListLinkOffset(&player->followers, offsetof(TrackPoseSource, playerLink));
    player->roots.objects = player->rootStore;
    return player;
}

// Sets whether the player keeps the pad from play while the animation runs: it takes or drops a hold on
// PAD_SELECT_SCENE.
void SetAnimationPlayerPadSelect(AnimationPlayer* self, s32 on)
{
#ifdef VERSION_EU
    if (on == (u8)self->padSelect) {
        return;
    }
#else
    if (on == self->padSelect) {
        return;
    }
#endif
    if (on) {
        AcquirePadSelectFlag(g_currentWorld);
    } else {
        ReleasePadSelectFlag(g_currentWorld);
    }
    self->padSelect = on;
}

// Moves the player's event cursor to its time: the first event not before it, or playing backwards
// the one after the last event not after it.
void SeekAnimationEventCursor(AnimationPlayer* self)
{
    Animation* anim = self->anim;
    s32 count = anim->timedEventCount;
    s32 i;
    if (count == 0) {
        return;
    }
    if (self->speed >= 0.0f) {
        i = 0;
        if (count > 0) {
            AnimEvent* events = anim->timedEvents;
            for (i = 0; i < anim->timedEventCount; i++) {
                if (events[i].time.f >= self->time) {
                    break;
                }
            }
        }
        self->nextEventIndex = i;
    } else {
        for (i = count - 1; i >= 0; i--) {
            AnimEvent* event = &anim->timedEvents[i];
            if (event->time.f <= self->time) {
                break;
            }
        }
        self->nextEventIndex = i + 1;
    }
}

// The pose source in the player's list whose owner matches the id, or null.
TrackPoseSource* FindAnimationPlayerPoseSource(AnimationPlayer* self, s32 ownerId)
{
    ListFrame frame;
    for (TrackPoseSource* follower = (TrackPoseSource*)self->followers.head; follower; follower = follower->playerLink.next) {
        if (MatchesObjectId(follower->owner, ownerId)) {
            return follower;
        }
    }
    return NULL;
}

// What an animation event builds on the stack, by its kind.
union EventScratch {
    ObjectMessage message;    // ANIM_EVENT_SEND_SPAWN_MESSAGE
    Vec4U pose[3];          // ANIM_EVENT_APPLY_TRACK_POSITION and _ROTATION
    ObjectNotice notice;    // the notifications
    void* args[3];          // ANIM_EVENT_SCRIPT_EVENT
};

// Runs one event of the animation (AnimEventKind says what each does). Ids are looked up from the
// player's object, or from the animation without one. A timed event passed backwards does the
// opposite for the paired kinds. *stop is set to 1 when the player must not run further events.
void RunAnimationEvent(AnimationPlayer* self, AnimEvent* event, s32* stop)
{
    EventScratch scratch;
    s32 reversed = 0;
    Animation* anim = self->anim;
    World* world = anim->world;

    if (self->speed < 0.0f && event >= anim->timedEvents && event < &anim->timedEvents[anim->timedEventCount]) {
        reversed = 1;
    }
    switch (event->kind) {
    case ANIM_EVENT_WAIT_FOR_VOICE:
        if (CheckStreamVoicePending()) {
            self->time = ClampBetween(event->time.f, 0.0f, anim->length);
            self->nextEventIndex--;
            *stop = 1;
        }
        break;
    case ANIM_EVENT_START_VOICE:
        StartStreamVoice(event->firstArg.fileKey);
        break;
    case ANIM_EVENT_STOP_VOICE:
        StopStreamVoice();
        break;
    case ANIM_EVENT_PLAY_SOUND: {
        s32 choice;
        if (event->firstArg.sound->count < 2) {
            choice = 0;
        } else {
            s32 skip = RandomIntInRange(0, event->firstArg.sound->count - 2);
            choice = (event->firstArg.sound->lastIndex + skip + 1) % event->firstArg.sound->count;
            event->firstArg.sound->lastIndex = choice;
        }
        s32 soundId = event->firstArg.sound->ids[choice];
        if (soundId == -1) {
            return;
        }
        s32 looping = IsSoundEntryLooping(soundId);
        if (self->sound && looping) {
            return;
        }
        BaseObject* target;
        if (event->firstArg.sound->targetId != OBJECT_ID_NONE) {
            BaseObject* scope = self->object ? self->object : self->anim;
            target = FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                         event->firstArg.sound->targetId, scope);
        } else {
            target = self->object;
        }
        if (target) {
            StartSoundEffect(soundId, looping ? &self->sound : NULL, (PlacedObject*)target, NULL,
                             (f32)event->firstArg.sound->farRange, (f32)event->firstArg.sound->nearRange,
                             event->firstArg.sound->baseVolume, event->firstArg.sound->pitch,
                             event->firstArg.sound->dopplerScale, NULL, NULL);
            if (looping && self->sound) {
                target->desc->sendNotification(target, OBJECT_NOTIFY_SOUND_STARTED, self->sound);
            }
        } else {
            StartSoundEffect(soundId, looping ? &self->sound : NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        }
        break;
    }
    case ANIM_EVENT_STOP_SOUND:
        if (self->sound) {
            EndPlayingSound(self->sound, 0);
        }
        break;
    case ANIM_EVENT_RESTORE_MUSIC:
        RestoreLevelMusic();
        break;
    case ANIM_EVENT_SILENCE_MUSIC:
        SilenceLevelMusic();
        break;
    case ANIM_EVENT_HOLD_AT_TIME:
        self->time = ClampBetween(event->time.f, 0.0f, anim->length);
        self->speed = 0.0f;
        break;
    case ANIM_EVENT_SET_TIME_AND_SPEED:
    case ANIM_EVENT_SET_TIME_AND_SPEED_ALT:
        self->time = event->firstArg.f;
        SetAnimationPlayerSpeed(self, event->secondArg.f);
        SeekAnimationEventCursor(self);
        UnsettleAnimationPlayerPoseSources(self);
        break;
    case ANIM_EVENT_SET_SPEED:
        SetAnimationPlayerSpeed(self, event->firstArg.f);
        break;
    case ANIM_EVENT_TRIGGER_STEP_SEQUENCE: {
        BaseObject* scope = self->object ? self->object : anim;
        StepSequence* sequence =
            (StepSequence*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, event->firstArg.i,
                                               scope);
        if (sequence) {
            TriggerStepSequence(sequence);
        }
        break;
    }
    case ANIM_EVENT_STOP_PLAYER:
        StopAnimationPlayer(self);
        *stop = 1;
        break;
    case ANIM_EVENT_SHOW_OBJECT:
    case ANIM_EVENT_HIDE_OBJECT: {
        s32 show = event->kind == ANIM_EVENT_SHOW_OBJECT;
        if (reversed) {
            show = !show;
        }
        BaseObject* scope = self->object ? self->object : anim;
        Collider* target = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                          event->firstArg.i, scope);
        if (!target) {
            return;
        }
        if (event->secondArg.f != 0.0f) {
            if (show) {
                FadeInPlacedObject(target, event->secondArg.f);
            } else {
                FadeOutPlacedObject(target, event->secondArg.f);
            }
        } else if (show) {
            target->desc->addToParent(target);
        } else {
            target->desc->removeFromParent(target);
        }
        break;
    }
    case ANIM_EVENT_SET_COLLIDER_ANCHORS: {
        BaseObject* scope = self->object ? self->object : self->anim;
        Collider* target = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                          event->firstArg.i, scope);
        if (target) {
            // A negative mode keeps the anchor's own
            s32 linear = event->secondArg.h.lo < 0 ? target->linearAnchor.mode : event->secondArg.h.lo;
            s32 angular = event->secondArg.h.hi < 0 ? target->angularAnchor.mode : event->secondArg.h.hi;
            SetColliderAnchors(target, linear, NULL, angular, NULL);
        }
        break;
    }
    case ANIM_EVENT_PUSH_CAMERA_CONTROLLER:
    case ANIM_EVENT_REMOVE_CAMERA_CONTROLLER: {
        s32 push = event->kind == ANIM_EVENT_PUSH_CAMERA_CONTROLLER;
        if (reversed) {
            push = !push;
        }
        CameraShot* shot = (CameraShot*)FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, event->firstArg.i, self->anim);
        if (shot) {
            if (push) {
                StartCameraShotView(shot);
            } else {
                StopCameraShotView(shot);
            }
        }
        break;
    }
    case ANIM_EVENT_PAD_SELECT_ON:
    case ANIM_EVENT_PAD_SELECT_OFF: {
        s32 select = event->kind == ANIM_EVENT_PAD_SELECT_ON;
        if (reversed) {
            select = !select;
        }
        SetAnimationPlayerPadSelect(self, select);
        break;
    }
    case ANIM_EVENT_SCRIPTED_ON:
    case ANIM_EVENT_SCRIPTED_OFF: {
        s32 scripted = event->kind == ANIM_EVENT_SCRIPTED_ON;
        if (reversed) {
            scripted = !scripted;
        }
        SetPlayerScripted(g_player, scripted);
        if (scripted && event->secondArg.i) {
            ApplyAnimationPlayerPoseSources(self, 1);
        }
        break;
    }
    case ANIM_EVENT_SELF_DRIVEN_ON:
    case ANIM_EVENT_SELF_DRIVEN_OFF: {
        TrackPoseSource* source = FindAnimationPlayerPoseSource(self, event->firstArg.i);
        if (source) {
            s32 release = event->kind != ANIM_EVENT_SELF_DRIVEN_ON;
            if (release != !reversed) {
                source->SetRotationMode(POSE_SOURCE_MODE_SELF_DRIVEN);
                source->positionMode = POSE_SOURCE_MODE_SELF_DRIVEN;
            } else {
                ChoosePoseSourceModes(source);
            }
        }
        break;
    }
    case ANIM_EVENT_DRIVE_POSITION:
    case ANIM_EVENT_UNDRIVE_POSITION:
    case ANIM_EVENT_DRIVE_ROTATION:
    case ANIM_EVENT_UNDRIVE_ROTATION: {
        s32 key;
        if (event->kind == ANIM_EVENT_DRIVE_POSITION || event->kind == ANIM_EVENT_DRIVE_ROTATION) {
            key = event->firstArg.drive->objectId;
        } else {
            key = event->firstArg.i;
        }
        TrackPoseSource* source = FindAnimationPlayerPoseSource(self, key);
        if (!source) {
            break;
        }
        switch (event->kind) {
        case ANIM_EVENT_DRIVE_POSITION:
            self->driven = source;
            self->positionFalloff = event;
            break;
        case ANIM_EVENT_UNDRIVE_POSITION:
            self->positionFalloff = NULL;
            if (!self->rotationFalloff) {
                self->driven = NULL;
            }
            break;
        case ANIM_EVENT_DRIVE_ROTATION:
            self->driven = source;
            self->rotationFalloff = event;
            break;
        case ANIM_EVENT_UNDRIVE_ROTATION:
            self->rotationFalloff = NULL;
            if (!self->positionFalloff) {
                self->driven = NULL;
            }
            break;
        }
        break;
    }
    case ANIM_EVENT_SCREEN_FADE:
        StartScreenFade(&g_screenFade, event->secondArg.fade, event->firstArg.h.lo);
        break;
    case ANIM_EVENT_FADE_SKIP:
        SetFadeSkipRequest(&g_screenFade, event->secondArg.fade, event->firstArg.h.lo);
        break;
    case ANIM_EVENT_LEVEL_EXIT:
        // Not from an episode's first level while Sly is still collecting its key
        if (g_player && g_player->state == PLAYER_STATE_KEY_SCENE && g_player->subState == PLAYER_SUBSTATE_KEY_COLLECTED
            && g_currentLevel == g_currentEpisode->levels) {
            return;
        }
        BeginLevelExit(event->firstArg.i, event->secondArg.i);
        break;
    case ANIM_EVENT_START_TIMER:
        ShowTimer(&g_timerElement, event->firstArg.f);
        StartTimerCounting(&g_timerElement);
        break;
    case ANIM_EVENT_STOP_TIMER:
        StopTimer(&g_timerElement);
        break;
    case ANIM_EVENT_START_ANIMATION: {
        Animation* started = (Animation*)FindNearestObjectById(world, event->firstArg.animation->animationId, anim->parent);
        BaseObject* object;
        if (event->firstArg.animation->objectId != OBJECT_ID_NONE) {
            object = FindNearestObjectById(anim->world, event->firstArg.animation->objectId, anim->parent);
        } else {
            object = NULL;
        }
        if (started) {
            CreateAnimationPlayerForObject(started, object, event->firstArg.animation->startTime,
                                           event->firstArg.animation->speed, 0, NULL);
        }
        break;
    }
    case ANIM_EVENT_SCALE_ON:
    case ANIM_EVENT_SCALE_OFF:
    case ANIM_EVENT_MORPHS_ON:
    case ANIM_EVENT_MORPHS_OFF: {
        TrackPoseSource* source = FindAnimationPlayerPoseSource(self, event->firstArg.i);
        s32 changed = 0;
        if (source) {
            AnimationTrack* track = &anim->tracks[source->trackIndex];
            switch (event->kind) {
            case ANIM_EVENT_SCALE_ON:
                if (track->scale) {
                    u8 previous = source->scaleMode;
                    source->scaleMode = POSE_SOURCE_MODE_SNAP;
                    changed = (u8)(previous + 1) < 2;
                }
                break;
            case ANIM_EVENT_SCALE_OFF:
                if (track->scale) {
                    s8 previous = source->scaleMode;
                    source->scaleMode = POSE_SOURCE_MODE_UNSET;
                    changed = previous != POSE_SOURCE_MODE_UNSET;
                }
                break;
            case ANIM_EVENT_MORPHS_ON:
                if (track->morphs) {
                    u8 previous = source->morphMode;
                    source->morphMode = POSE_SOURCE_MODE_SNAP;
                    changed = (u8)(previous + 1) < 2;
                }
                break;
            case ANIM_EVENT_MORPHS_OFF:
                if (track->morphs) {
                    s8 previous = source->morphMode;
                    source->morphMode = POSE_SOURCE_MODE_UNSET;
                    changed = previous != POSE_SOURCE_MODE_UNSET;
                }
                break;
            }
        }
        if (changed) {
            source->owner->descriptor()->chooseActivePoseSources(source->owner);
        }
        break;
    }
    case ANIM_EVENT_APPLY_TRACK_POSITION:
    case ANIM_EVENT_APPLY_TRACK_ROTATION: {
        TrackPoseSource* source = FindAnimationPlayerPoseSource(self, event->firstArg.i);
        if (!source) {
            break;
        }
        AnimationTrack* track = &anim->tracks[source->trackIndex];
        PlacedObject* object = source->owner;
        if (event->kind == ANIM_EVENT_APPLY_TRACK_POSITION) {
            track->pos->vt->evaluate(track->pos, object, event->time.f, self->speed, 0, (Vec4*)&scratch.pose[0],
                                     (Vec4*)&scratch.pose[1]);
            object->descriptor()->setPosition(object, (Vec4*)&scratch.pose[0]);
            object->descriptor()->setVelocity(object, (Vec4*)&scratch.pose[1]);
        } else {
            track->rot->vt->evaluate(track->rot, object, 0, (Mat3*)&scratch.pose[2], (Vec4*)&scratch.pose[0], event->time.f,
                                     self->speed);
            object->descriptor()->setRotation(object, (Mat3*)&scratch.pose[2]);
            object->descriptor()->setSpin(object, (Vec4*)&scratch.pose[0]);
        }
        break;
    }
    case ANIM_EVENT_VIBRATION:
        StartPadRecordPattern(&g_padRecord, event->firstArg.h.hi, (f32)event->firstArg.h.lo * ANIMATION_SECONDS_PER_TICK);
        break;
    case ANIM_EVENT_NOTIFY_OBJECT: {
        BaseObject* target;
        if (event->firstArg.i == OBJECT_ID_NONE) {
            target = self->object;
        } else {
            target = FindNearestObjectById(world, event->firstArg.i, self->object);
        }
        if (!target) {
            break;
        }
        scratch.notice.value = event->secondArg.i;
        scratch.notice.player = self;
        target->desc->sendNotification(target, OBJECT_NOTIFY_ANIMATION_MESSAGE, &scratch.notice);
        break;
    }
    case ANIM_EVENT_MARKER:
        scratch.notice.time = event->time.f;
        scratch.notice.code = event->firstArg.i;
        scratch.notice.player = self;
        NotifyAnimationPlayerCallbacks(self, OBJECT_NOTIFY_ANIMATION_MARKER, &scratch.notice);
        break;
    case ANIM_EVENT_SCRIPT_EVENT:
        scratch.args[1] = &event->firstArg;
        scratch.args[0] = &self;
        TriggerScriptEvent(self->anim, SCRIPT_EVENT_ANIMATION_SCRIPT, 2, scratch.args);
        break;
    case ANIM_EVENT_OBJECT_CALLBACK: {
        if (!self->object) {
            break;
        }
        BaseObject* target = FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, event->firstArg.i,
                                                 self->object);
        if (!target) {
            break;
        }
        scratch.notice.reached = (PlacedObject*)target;
        scratch.notice.eventTime = event->time.f;
        scratch.notice.player = self;
        NotifyAnimationPlayerCallbacks(self, OBJECT_NOTIFY_ANIMATION_OBJECT, &scratch.notice);
        break;
    }
    case ANIM_EVENT_SELECT_MORPH_PRESET: {
        PlacedObject* target =
            (PlacedObject*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, event->firstArg.i,
                                               self->object);
        if (target) {
            SelectMorphPreset(target, event->secondArg.i);
        }
        break;
    }
    case ANIM_EVENT_CREATE_STATE_WALKER: {
        BaseObject* scope = self->object ? self->object : self->anim;
        StateGraph* graph = (StateGraph*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                             event->firstArg.h.lo, scope);
        if (!graph) {
            break;
        }
        BaseObject* walked = FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                 event->firstArg.h.hi, scope);
        StateWalker* walker = FindStateWalkerForObject(graph, walked);
        if (!walker) {
            walker = CreateStateWalker(graph, walked, event->secondArg.h.lo, ANIMATION_PLAYER_FOLLOW_CURVES);
        }
        SetStateWalkerTarget(walker, event->secondArg.h.lo);
        break;
    }
    case ANIM_EVENT_DESTROY_STATE_WALKER: {
        StateWalker* walker = NULL;
        BaseObject* scope = self->object ? self->object : self->anim;
        StateGraph* graph = (StateGraph*)FindNearestObjectById(world, event->firstArg.i, scope);
        if (graph) {
            walker = FindStateWalkerForObject(graph, FindNearestObjectById(world, event->secondArg.i, scope));
        }
        if (walker) {
            DestroyStateWalker(walker);
        }
        break;
    }
    case ANIM_EVENT_SEND_SPAWN_MESSAGE: {
        EventSpawnMessage* spawn = event->firstArg.spawn;
        BaseObject* scope = self->object ? self->object : anim;
        BaseObject* target = FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, spawn->spawnerId,
                                                 scope);
        if (!target) {
            break;
        }
        scratch.message.flags = 0;
        if (spawn->targetId != OBJECT_ID_NONE) {
            BaseObject* source = FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, spawn->targetId, scope);
            if (source) {
                if (IsObjectOfKind(source, CLASS_PLACED_OBJECT)) {
                    scratch.message.owner = (PlacedObject*)source;
                    scratch.message.flags |= SPAWN_MESSAGE_TARGET;
                } else if (IsObjectOfKind(source, CLASS_POINT_OBJECT)) {
                    scratch.message.flags |= SPAWN_MESSAGE_POINT;
                    ConvertPositionToWorld(source, &scratch.message.point);
                } else if (IsObjectOfKind(source, CLASS_TRANSFORM_OBJECT)) {
                    scratch.message.flags |= SPAWN_MESSAGE_POINT;
                    GetObjectWorldPosition(source, &scratch.message.point);
                }
            }
        }
        if (!scratch.message.flags) {
            if (target->parent && IsObjectAttached(target->parent)) {
                scratch.message.flags |= SPAWN_MESSAGE_TARGET;
                scratch.message.owner = target->parent;
            } else {
                scratch.message.flags |= SPAWN_MESSAGE_POINT;
                GetObjectWorldPosition(target, &scratch.message.point);
            }
        }
        if (spawn->linkedObjectId != OBJECT_ID_NONE) {
            Collider* source = (Collider*)FindFirstObjectById(world, OBJECT_SEARCH_NEAREST, spawn->linkedObjectId, scope);
            if (source) {
                scratch.message.linkedObject = source;
                scratch.message.flags |= SPAWN_MESSAGE_LINKED_OBJECT;
            }
        }
        if (spawn->scale != 1.0f) {
            scratch.message.flags |= SPAWN_MESSAGE_SCALE | SPAWN_MESSAGE_EFFECT_SCALE;
            scratch.message.scale = spawn->scale;
        }
        target->desc->receiveMessage(target, &scratch.message);
        break;
    }
    case ANIM_EVENT_SHOW_LETTERBOX:
        ShowLetterbox(world);
        break;
    case ANIM_EVENT_HIDE_LETTERBOX:
        HideLetterbox(world);
        break;
    case ANIM_EVENT_QUEUE_MOVIE:
        QueueMovie(&g_moviePlayer, event->firstArg.fileKey);
        break;
    case ANIM_EVENT_SHOW_CREDITS:
        g_openingCredits.vt->setClock(&g_openingCredits, &self->time);
        ShowOpeningCredits(&g_openingCredits, event->secondArg.h.lo, (f32)event->firstArg.h.lo, (f32)event->firstArg.h.hi);
        break;
    case ANIM_EVENT_HIDE_CREDITS:
        g_openingCredits.vt->setClock(&g_openingCredits, NULL);
        HideOpeningCredits(&g_openingCredits);
        break;
    case ANIM_EVENT_POST_CREDIT_LINE:
        PostOpeningCreditsLine(&g_openingCredits, event->firstArg.h.lo, event->secondArg.caption,
                               (f32)event->firstArg.h.hi / 256.0f);
        break;
    case ANIM_EVENT_ENTER_MEMORY_CARD_CHECK: {
        ElementStack* stack = &g_elementStack;
        STORE_WORD(&stack->resumeState, 0);
        SetElementStackState(stack, ELEMENT_STACK_MEMORY_CARD);
        break;
    }
    case ANIM_EVENT_ENTER_TITLE:
        g_elementStack.resumeState = ELEMENT_STACK_TITLE;
        SetElementStackState(&g_elementStack, ELEMENT_STACK_TITLE);
        break;
    case ANIM_EVENT_SET_WORLD_BRIGHTNESS:
        SetWorldBrightness(world, event->firstArg.f);
        break;
    case ANIM_EVENT_SET_WORLD_BRIGHTNESS_TARGET:
        SetWorldBrightnessTarget(world, event->firstArg.f);
        break;
    case ANIM_EVENT_BIND_PLAYER_COMMANDS: {
        BaseObject* scope = self->object ? self->object : anim;
        PlayerCommandQueue* queue =
            (PlayerCommandQueue*)FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                     event->firstArg.i, scope);
        if (queue) {
            BindPlayerCommandQueue(queue, g_player);
        }
        break;
    }
    }
}

// Times closer than this count as equal; speeds below it as stopped.
#define ANIM_TIME_EPSILON 0.0001f

// Catches up after a jump to a new time: runs the events passed that leave a lasting state, and
// stays at a stop event (*stop set to 1).
void RunSeekAnimationEvents(AnimationPlayer* self, Animation* anim, s32* stop)
{
    f32 limit = self->time + ANIM_TIME_EPSILON;
    if (anim->timedEventCount == 0) {
        return;
    }
    while (self->nextEventIndex < anim->timedEventCount && anim->timedEvents[self->nextEventIndex].time.f < limit) {
        AnimEvent* event = &anim->timedEvents[self->nextEventIndex++];
        switch (event->kind) {
        case ANIM_EVENT_STOP_PLAYER:
            self->time = event->time.f;
            self->speed = 0.0f;
            *stop = 1;
            return;
        case ANIM_EVENT_SHOW_OBJECT:
        case ANIM_EVENT_HIDE_OBJECT:
        case ANIM_EVENT_PAD_SELECT_ON:
        case ANIM_EVENT_PAD_SELECT_OFF:
        case ANIM_EVENT_SET_COLLIDER_ANCHORS:
        case ANIM_EVENT_SELF_DRIVEN_ON:
        case ANIM_EVENT_SELF_DRIVEN_OFF:
        case ANIM_EVENT_START_ANIMATION:
        case ANIM_EVENT_MARKER:
            RunAnimationEvent(self, event, stop);
            break;
        }
    }
}

// Runs the timed events between the event cursor and the player's time, in the direction it plays,
// until one sets *stop.
void RunAnimationEventsToTime(AnimationPlayer* self, Animation* anim, s32* stop)
{
    if (anim->timedEventCount == 0) {
        return;
    }
    for (;;) {
        // The next event is behind the time (or at it, playing forward): run it and step forward
        if (self->nextEventIndex < anim->timedEventCount) {
            if (anim->timedEvents[self->nextEventIndex].time.f < self->time
                || (self->time == anim->timedEvents[self->nextEventIndex].time.f && self->speed > 0.0f)) {
                RunAnimationEvent(self, &anim->timedEvents[self->nextEventIndex++], stop);
                if (*stop) {
                    return;
                }
                continue;
            }
        }
        // The previous event is ahead of the time (or at it, playing backward): step back and run it
        if (self->nextEventIndex <= 0) {
            return;
        }
        if (self->time < anim->timedEvents[self->nextEventIndex - 1].time.f
            || (self->time == anim->timedEvents[self->nextEventIndex - 1].time.f && self->speed < 0.0f)) {
            self->nextEventIndex--;
            RunAnimationEvent(self, &anim->timedEvents[self->nextEventIndex], stop);
            if (*stop) {
                return;
            }
            continue;
        }
        return;
    }
}

// Gives an ended animation player back to the world's pool.
void FreeEndedAnimationPlayer(AnimationPlayer* player)
{
    RemoveFromList(&g_currentWorld->endedAnimationPlayers, player);
    PushFreeSlot(&g_currentWorld->animationPlayerPool, player);
}

// Ends an animation player: runs the end events, tells its listeners and the animation's script,
// and releases what it holds. The player itself is freed later (FreeEndedAnimationPlayer).
void StopAnimationPlayer(AnimationPlayer* self)
{
    ListFrame it;
    Animation* anim = self->anim;
    World* world = anim->world;
    // The end events and the callbacks, then out of every list
    for (s32 i = 0; i < anim->endEventCount; i++) {
        s32 stop = 0;
        RunAnimationEvent(self, &anim->endEvents[i], &stop);
    }
    NotifyAnimationPlayerCallbacks(self, OBJECT_NOTIFY_ANIMATION_STOPPED, self);
    ReleaseCallRecords(world, self->callbacks);
    self->callbacks = NULL;
    UnregisterActivationGroup(world, &self->roots);
    SetAnimationPlayerPadSelect(self, 0);
    RemoveQueuedCalls(world, QUEUED_CALL_MATCH_ARG, NULL, self, -1, 0);
    RemoveFromList(&anim->players, self);
    if (anim->frameStepClock) {
        RemoveFromList(&world->stepClockAnimationPlayers, self);
    } else {
        RemoveFromList(&world->animationPlayers, self);
    }
    AppendToList(&world->endedAnimationPlayers, self);
    // Release the pose sources the player drives
    BeginListWalk(&it, &self->followers);
    PoseSource* follower;
    while ((follower = NextInList<PoseSource>(&it))) {
        follower->vt->release(follower, RELEASE_CONSTRAIN_ALL);
    }
    if (self->sound) {
        DetachPlayingSoundHandle(&self->sound);
    }
    BaseObject** object = &self->object;
    TriggerScriptEvent(anim, SCRIPT_EVENT_ANIMATION_STOPPED, 1, &object);
    EndListWalk(&it);
}

// Releases the player's pose source of the owner with the id, if it has one (flags: PoseSourceReleaseFlag).
void ReleaseAnimationPlayerPoseSource(AnimationPlayer* player, s32 ownerId, s32 flags)
{
    PoseSource* follower = FindAnimationPlayerPoseSource(player, ownerId);
    if (follower) {
        follower->vt->release(follower, flags);
    }
}

// How fast a player runs with its driven object at a distance from where the animation wants it: at
// full speed within the event's near distance, slowing to 0.15 of it at its far distance.
f32 GetDriveFalloffScale(AnimEvent* event, f32 distance)
{
    EventDrive* range = event->firstArg.drive;
    f32 scale;
    if (distance < range->nearDistance) {
        scale = 1.0f;
    } else if (range->farDistance <= distance) {
        scale = 0.15f;
    } else {
        // From 0.15 at the far distance up to 1 at the near one
        scale = (distance - range->farDistance) / (range->nearDistance - range->farDistance);
        scale = scale * 0.85f + 0.15f;
    }
    return scale;
}

// Brings a time past either end of the animation back by its end mode: held at the end, wrapped
// around, or bounced back with the speed reversed. True when the time was past an end.
s32 ApplyAnimationLoopMode(AnimationPlayer* self, f32* time, f32* speed)
{
    s32 outside = 0;
    Animation* anim = self->anim;
    f32 now = *time;
    f32 length = anim->length;
    if (length <= now) {
        // Past the end: hold there, wrap or bounce back
        switch (anim->endMode) {
        case ANIM_END_HOLD:
            if (length < now) {
                *time = length;
                *speed = 0.0f;
            }
            break;
        case ANIM_END_LOOP:
            *time = FloatRemainder(now, length);
            break;
        case ANIM_END_PING_PONG: {
            // A round trip lasts twice the length; on its way back the time mirrors
            f32 roundTrip = 2.0f * length;
            s32 onWayBack = 1;
            if (roundTrip <= now) {
                *time = FloatRemainder(now, roundTrip);
                if (*time < anim->length) {
                    onWayBack = 0;
                }
                *speed = fabsf(*speed);
            }
            if (onWayBack) {
                *time = roundTrip - *time;
                *speed = -*speed;
            }
            break;
        }
        }
        outside = 1;
    } else if (now < 0.0f) {
        // Before the start: the same, the other way
        switch (anim->endMode) {
        case ANIM_END_HOLD:
            *time = 0.0f;
            *speed = 0.0f;
            break;
        case ANIM_END_LOOP:
            *time = WrapModulo(now, length);
            break;
        case ANIM_END_PING_PONG:
            now = -now;
            if (now <= length) {
                *time = now;
                *speed = -*speed;
            } else {
                f32 roundTrip = 2.0f * length;
                *speed = fabsf(*speed);
                f32 wrapped = WrapModulo(*time, roundTrip);
                *time = wrapped;
                if (anim->length <= wrapped) {
                    *time = roundTrip - wrapped;
                    *speed = -*speed;
                }
            }
            break;
        }
        outside = 1;
    }
    return outside;
}

// Runs an animation player for a frame. It waits while an object it poses is frozen, and slows down
// while its driven object lags behind (GetDriveFalloffScale). The listeners are told when it
// reaches the end of an animation that holds there, and each time around for one that loops, when
// the objects whose curves do not close are put back at the start. The objects read their tracks
// when they move.
void UpdateAnimationPlayer(AnimationPlayer* self, f32 dt)
{
    ListFrame frame;
    Animation* anim = self->anim;
    TrackPoseSource* follower;

    if (!anim->world->beatBossLoaded) {
        for (follower = (TrackPoseSource*)self->followers.head; follower; follower = follower->playerLink.next) {
            if (follower->owner->flags & PLACED_FLAG_FROZEN) {
                EndPlayingSound(self->sound, 0);
                return;
            }
        }
    }
    if (fabsf(self->speed) < ANIM_TIME_EPSILON) {
        return;
    }
    // Slow down as the driven object strays from its track's position or rotation
    f32 weight = 1.0f;
    if (self->driven) {
        AnimEvent* positionFalloff = self->positionFalloff;
        if (positionFalloff) {
            follower = self->driven;
            Vec4 pos;
            Vec4 offset;
            follower->vt->getPosition(follower, 0.0f, &pos, NULL);
            Vu0::Q(offset) = Vu0::Sub(Vu0::Q(follower->owner->pos), Vu0::Q(pos));
            if (follower->positionMode == POSE_SOURCE_MODE_SELF_DRIVEN) {
                offset.z = 0.0f; // a self-driven position ignores height
            }
            f32 scale = GetDriveFalloffScale(positionFalloff, Vu0::ToFloat(Vu0::Length(Vu0::Q(offset))));
            if (scale < weight) {
                weight = scale;
            }
        }
        AnimEvent* rotationFalloff = self->rotationFalloff;
        if (rotationFalloff) {
            follower = self->driven;
            Mat3 rot;
            Mat3 rel;
            follower->vt->getRotation(follower, 0.0f, &rot, NULL);
            ComputeTurnBetweenRotations(&follower->owner->rot, &rot, &rel);
            f32 scale = GetDriveFalloffScale(rotationFalloff, Arccosine(GetMatrixRotationCosine(&rel)));
            if (scale < weight) {
                weight = scale;
            }
        }
        weight = ClampBetween(weight, 0.0f, 1.0f);
        if (weight < ANIM_TIME_EPSILON) {
            return;
        }
    }
    // The delay takes its part of dt first
    if (self->delay > 0.0f) {
        self->delay -= dt;
        if (self->delay <= 0.0f) {
            dt = -self->delay;
            self->delay = 0.0f;
        } else {
            dt = 0.0f;
        }
    }
    // Advance, run the events passed, apply the end mode and run the events again
    self->time += dt * self->speed * weight;
    s32 stop = 0;
    s32 looped = 0;
    s32 ended = 0;
    RunAnimationEventsToTime(self, anim, &stop);
    if (stop) {
        return;
    }
    if (ApplyAnimationLoopMode(self, &self->time, &self->speed)) {
        switch (anim->endMode) {
        case ANIM_END_HOLD:
            ended = 1;
            break;
        case ANIM_END_LOOP:
            looped = 1;
            self->nextEventIndex = self->speed <= 0.0f ? anim->timedEventCount : 0;
            break;
        }
    }
    RunAnimationEventsToTime(self, anim, &stop);
    if (stop) {
        return;
    }
    // The roots may move again; a loop puts the followers of open curves back at their start
    for (s32 i = 0; i < self->roots.count; i++) {
        ResetRootRestFrames(self->roots.objects[i]);
    }
    if (looped) {
        for (follower = (TrackPoseSource*)self->followers.head; follower; follower = follower->playerLink.next) {
            AnimationTrack* track = &anim->tracks[follower->trackIndex];
            if (track->pos && !track->pos->closed && follower == follower->owner->positionSource) {
                Vec4 pos;
                Vec4 velocity;
                follower->vt->getPosition(follower, 0.0f, &pos, &velocity);
                follower->owner->descriptor()->setPosition(follower->owner, &pos);
                follower->owner->descriptor()->setVelocity(follower->owner, &velocity);
            }
            if (track->rot && !track->rot->closed && follower == follower->owner->rotationSource) {
                Mat3 rot;
                Vec4 spin;
                follower->vt->getRotation(follower, 0.0f, &rot, &spin);
                follower->owner->descriptor()->setRotation(follower->owner, &rot);
                follower->owner->descriptor()->setSpin(follower->owner, &spin);
            }
        }
    }
    if (ended || looped) {
        NotifyAnimationPlayerCallbacks(self, ended ? OBJECT_NOTIFY_ANIMATION_ENDED : OBJECT_NOTIFY_ANIMATION_LOOPED, self);
    }
}

// Moves a player to a time, measured as the mode says, and sets its speed, posing its objects at
// once. A stop event passed on the way stops the player.
void SeekAnimationPlayer(AnimationPlayer* self, s32 mode, f32 time, f32 speed)
{
    s32 stop = 0;
    f32 target;
    switch (mode) {
    case ANIM_SEEK_ABSOLUTE:
        target = time;
        break;
    case ANIM_SEEK_RELATIVE:
        target = self->time + time;
        break;
    case ANIM_SEEK_FROM_END:
    case ANIM_SEEK_FROM_END_WITH_EVENTS:
        target = self->anim->length + time;
        break;
    }
    SetAnimationPlayerSpeed(self, speed);
    if (target == self->time) {
        return;
    }
    self->time = target;
    if (mode == ANIM_SEEK_FROM_END_WITH_EVENTS) {
        RunSeekAnimationEvents(self, self->anim, &stop);
    } else {
        SeekAnimationEventCursor(self);
    }
    ApplyAnimationPlayerPoseSources(self, 0);
    UnsettleAnimationPlayerPoseSources(self);
    if (stop) {
        StopAnimationPlayer(self);
    }
}

// Poses the objects of the player's tracks at once; with settle set, tracks they ramp or spring toward too.
void ApplyAnimationPlayerPoseSources(AnimationPlayer* self, s32 settle)
{
    ListFrame frame;
    for (TrackPoseSource* follower = (TrackPoseSource*)self->followers.head; follower; follower = follower->playerLink.next) {
        ApplyPoseSource(follower, settle);
    }
}

// Has the objects of the player's tracks approach them again.
void UnsettleAnimationPlayerPoseSources(AnimationPlayer* self)
{
    ListFrame frame;
    for (TrackPoseSource* follower = (TrackPoseSource*)self->followers.head; follower; follower = follower->playerLink.next) {
        UnsettlePoseSource(follower);
    }
}

// The time near t at which a track's path passes closest to a point: where the point's offset from
// the path turns from ahead of the path's direction to behind it. Steps of 0.2 bracket it, halving
// narrows the bracket to 0.05 and a linear step finds the time. For a point farther than radius at t it is
// t itself.
void RefineNearestAnimationPathTime(f32 end, f32 radius, AnimationTrack* track, PlacedObject* owner, Vec4* point, f32 t,
                                    f32* outT, Vec4* outPos, Vec4* outDir)
{
    Vec4 pos;
    Vec4 dir;
    Vec4 offset;
    Vec4 loPos;
    Vec4 hiPos;
    Vec4 loDir;
    Vec4 hiDir;
    f32 loT;
    f32 hiT;
    f32 loDot;
    f32 hiDot;
    track->pos->vt->evaluate(track->pos, owner, t, 1.0f, 0, &pos, &dir);
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*point), Vu0::Q(pos));
    s32 far = radius * radius < Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(offset)));
    if (!far) {
        f32 dot = Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(dir)));
        if (!(fabsf(dot) < ANIM_TIME_EPSILON)) {
            // Bracket the crossing with steps of 0.2 toward it
            f32 step;
            s32 behind;
            if (dot > 0.0f) {
                loDot = dot;
                loPos = pos;
                loDir = dir;
                step = 0.2f;
                loT = t;
                behind = 0;
            } else {
                hiPos = pos;
                hiDot = dot;
                hiDir = dir;
                hiT = t;
                step = -0.2f;
                behind = 1;
            }
            t = ClampBetween(t + step, 0.0f, end);
            for (;;) {
                track->pos->vt->evaluate(track->pos, owner, t, 1.0f, 0, &pos, &dir);
                Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*point), Vu0::Q(pos));
                dot = Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(dir)));
                if (behind) {
                    if (dot > 0.0f || t == 0.0f) {
                        loPos = pos;
                        loT = t;
                        loDir = dir;
                        loDot = dot;
                        break;
                    }
                } else if (dot < 0.0f || end - ANIM_TIME_EPSILON < t) {
                    hiT = t;
                    hiDot = dot;
                    hiPos = pos;
                    hiDir = dir;
                    break;
                }
                t = ClampBetween(t + step, 0.0f, end);
            }
            // Halve the bracket down to 0.05
            while (hiT - loT > 0.05f) {
                t = (hiT + loT) * 0.5f;
                track->pos->vt->evaluate(track->pos, owner, t, 1.0f, 0, &pos, &dir);
                Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*point), Vu0::Q(pos));
                dot = Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(dir)));
                if (dot > 0.0f) {
                    loT = t;
                    loDot = dot;
                    loPos = pos;
                    loDir = dir;
                } else {
                    hiPos = pos;
                    hiT = t;
                    hiDir = dir;
                    hiDot = dot;
                }
            }
            // Then a linear step between its ends
            f32 span = hiDot - loDot;
            if (fabsf(span) > ANIM_TIME_EPSILON) {
                f32 blend = ClampBetween(hiDot / span, 0.0f, 1.0f);
                t = loT * blend + (1.0f - blend) * hiT;
                track->pos->vt->evaluate(track->pos, owner, t, 1.0f, 0, &pos, &dir);
            } else {
                t = loT;
                pos = loPos;
                dir = loDir;
            }
        }
    }
    if (outT) {
        *outT = t;
    }
    if (outPos) {
        *outPos = pos;
    }
    if (outDir) {
        *outDir = dir;
    }
}

// Sets a player's speed, before the player's own scale and the animation's assist factor.
void SetAnimationPlayerSpeed(AnimationPlayer* self, f32 speed)
{
    self->speed = speed * self->speedScale * self->anim->assistSpeed;
}

// Sets a player's speed scale, changing its current speed with it.
void SetAnimationPlayerSpeedScale(AnimationPlayer* self, f32 scale)
{
    f32 oldFactor = self->speedScale * self->anim->assistSpeed;
    f32 baseSpeed = self->speed;
    if (oldFactor != 0.0f) {
        baseSpeed /= oldFactor;
    }
    self->speedScale = scale;
    SetAnimationPlayerSpeed(self, baseSpeed);
}

// Sets the key of each of the player's pose sources and sorts the pose sources of its owner again.
// Bug: the player's own sortKey is not set, so a script always reads it as 0.
void SetAnimationPlayerSortKey(AnimationPlayer* self, s32 sortKey)
{
    ListFrame frame;
    for (TrackPoseSource* follower = (TrackPoseSource*)self->followers.head; follower; follower = follower->playerLink.next) {
        follower->key = sortKey;
        SortPoseSources(follower->owner);
    }
}

// Tells the player's object, then everything that listens to the player.
void NotifyAnimationPlayerCallbacks(AnimationPlayer* self, s32 kind, void* arg)
{
    if (self->object) {
        self->object->desc->sendNotification(self->object, kind, arg);
    }
    QueuedCall* callback = self->callbacks;
    while (callback) {
        QueuedCall* next = callback->next; // the callback may remove itself
        callback->notify(callback->arg, kind, arg);
        callback = next;
    }
}

// Has a function called with the player's notifications, and with ctx.
void AddAnimationPlayerCallback(AnimationPlayer* self, NotificationFn fn, void* ctx)
{
    AddCallbackNode(self->anim->world, (ObjectCallback**)&self->callbacks, fn, ctx);
}

// Has an object told of the player's notifications.
void AddAnimationPlayerListener(AnimationPlayer* self, BaseObject* listener)
{
    AddCallbackNode(self->anim->world, (ObjectCallback**)&self->callbacks,
                    (NotificationFn)listener->desc->handleNotification, listener);
}

// Sets a teleport volume up: it does not move, and has no object to send things to.
void InitTeleportVolume(TeleportVolume* self)
{
    InitCollider(self);
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
    self->destinationId = OBJECT_ID_NONE;
}

// Copies a teleport volume; a root one gets contact pairs of its own.
void CopyTeleportVolume(TeleportVolume* self, TeleportVolume* src)
{
    CopyCollider(self, src);
    if (!self->parent) {
        InitContactPairFlags(self->world, self);
    }
}

// Finds the place a teleport volume sends things to: the point object destinationId names or, without
// an id, its only child, which must be a point object and is taken out of the tree.
void StartTeleportVolume(TeleportVolume* self)
{
    StartPlacedObject(self);
    if (self->destinationId != OBJECT_ID_NONE) {
        self->destinationPoint = (PointObject*)FindNearestObjectById(self->world, self->destinationId, self);
        self->mode = TELEPORT_TO_POINT_OBJECT;
        return;
    }
    ListFrame walk;
    BeginListWalk(&walk, &self->children);
    PointObject* child = NextInList<PointObject>(&walk);
    if (!child || !IsObjectOfKind(child, CLASS_POINT_OBJECT)) {
        EndListWalk(&walk);
        return;
    }
    if (NextInList<BaseObject>(&walk)) {
        EndListWalk(&walk); // more than one child
        return;
    }
    TransformPointBetweenFrames(self, NULL, &child->pos, &self->destinationPos);
    self->mode = TELEPORT_TO_POSITION;
    child->desc->removeFromParent(child);
    EndListWalk(&walk);
}

// Puts the object that touched the volume at its place, at rest.
void UpdateTeleportVolume(TeleportVolume* self, f32 dt)
{
    UpdateCollider(self, dt);
    if (self->pendingTarget) {
        self->pendingTarget->descriptor()->setVelocity(self->pendingTarget, &g_zeroVector);
        self->pendingTarget->descriptor()->setSpin(self->pendingTarget, &g_zeroVector);
        switch (self->mode) {
        case TELEPORT_TO_POSITION:
            self->pendingTarget->descriptor()->setPosition(self->pendingTarget, &self->destinationPos);
            break;
        case TELEPORT_TO_POINT_OBJECT: {
            Vec4 location;
            TransformPointBetweenFrames(self->destinationPoint->parent, NULL, &self->destinationPoint->pos, &location);
            self->pendingTarget->descriptor()->setPosition(self->pendingTarget, &location);
            break;
        }
        }
        self->placedTarget = self->pendingTarget;
        self->pendingTarget = NULL;
    }
}

// Whether the volume lets a collider through: one its lists name (by object id or class), or for a
// volume that takes only those listed, any other.
s32 TestTeleportVolumeIgnoresContact(TeleportVolume* self, Collider* other)
{
    if (TestCollidersIgnoreContact(self, other)) {
        return 1;
    }
    s32 listed;
    s32 i;
    for (i = 0; i < self->objectIds.count; i++) {
        if (MatchesObjectId(other, self->objectIds.items[i])) {
            break;
        }
    }
    if (i < self->objectIds.count) {
        listed = 1;
    } else {
        s32 j;
        for (j = 0; j < self->classIds.count; j++) {
            if (IsObjectOfKind(other, self->classIds.items[j])) {
                break;
            }
        }
        listed = j < self->classIds.count;
    }
    if (self->ignoresListed) {
        return listed;
    }
    return !listed;
}

// Something touches the volume, which is end `end` of the contact: the script is told, and the object is
// due to be moved, unless the last one moved has not cleared the place yet.
void HandleTeleportVolumeContact(TeleportVolume* self, BodyContact* contact, s32 end)
{
    Vec4 place;
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    Collider** otherPart = &contact->end[1 - end].part;
    TriggerScriptEvent(self, SCRIPT_EVENT_PAIR_CONTACT, 1, &otherPart);
    // Not while the last one moved is still within twice its radius of the place
    if (self->mode != TELEPORT_INACTIVE && !self->pendingTarget) {
        if (self->placedTarget) {
            switch (self->mode) {
            case TELEPORT_TO_POSITION:
                place = self->destinationPos;
                break;
            case TELEPORT_TO_POINT_OBJECT:
                TransformPointBetweenFrames(self->destinationPoint->parent, NULL, &self->destinationPoint->pos, &place);
                break;
            }
            f32 distance = Vu0::ToFpuFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->placedTarget->worldPos), Vu0::Q(place))));
            s32 close = distance <= self->placedTarget->outerRadius * 2.0f;
            if (close) {
                return;
            }
        }
        self->pendingTarget = contact->end[1 - end].body;
    }
}

// Adds an object id to the volume's list.
// Bug: nothing stops an id past OBJECT_ID_LIST_CAPACITY from being written after the list; the class ids are the same.
void AddTeleportVolumeObjectId(TeleportVolume* self, s32 id)
{
    self->objectIds.items[self->objectIds.count++] = id;
}

// Adds a class id to the volume's list.
void AddTeleportVolumeClassId(TeleportVolume* self, s32 classId)
{
    self->classIds.items[self->classIds.count++] = classId;
}

#define STREAM_CHUNK_SIZE 0x4000        // one half of the reader's double buffer
#define STREAM_BUFFER_ALIGNMENT 64      // the buffer's: the end of the reads' DMA
#define DISC_SECTOR_SIZE 2048

// Sets up a reader over memory of two chunks, and STREAM_BUFFER_ALIGNMENT - 1 bytes to align them.
StreamReader::StreamReader(u8* memory)
{
    sector = 0;
    buffer = ((sptr)memory + (STREAM_BUFFER_ALIGNMENT - 1)) & -STREAM_BUFFER_ALIGNMENT;
    fileHandle = -1;
    pendingDest = 0;
    readyStart = 0;
    total = 0;
    remaining = 0;
    pendingLength = 0;
    usedLength = 0;
    readyLength = 0;
}

StreamReader::~StreamReader()
{
    CloseStreamReader(this);
}

// Opens a stream over a file of the disc.
s32 OpenSectorStreamRange(StreamReader* self, DiscFileRange* range)
{
    return OpenSectorStream(self, range->sector, range->size);
}

// Opens a stream of size bytes of disc data from a sector and starts reading; always true.
s32 OpenSectorStream(StreamReader* self, s32 sector, s32 size)
{
    self->sector = sector;
    self->total = size;
    self->remaining = size;
    self->sourceKind = STREAM_SOURCE_DISC;
    self->readyStart = self->buffer;
    self->readyLength = 0;
    self->usedLength = 0;
    StartChunkRead(self);
    return 1;
}

// Closes the stream, waiting for a disc read under way.
void CloseStreamReader(StreamReader* self)
{
    switch (self->sourceKind) {
    case STREAM_SOURCE_FILE:
        if (self->fileHandle >= 0) {
            CloseFile(self->fileHandle);
        }
        self->fileHandle = -1;
        break;
    case STREAM_SOURCE_DISC:
        if (IsReadPending(self)) {
            SyncDiscNCommand(DISC_SYNC_WAIT); // wait for the read in flight
            CommitChunk(self);
        }
        self->sector = 0;
        break;
    }
    self->sourceKind = STREAM_SOURCE_CLOSED;
}

// Starts reading the next chunk into the half of the buffer that is not in use, unless a read is
// under way or nothing is left.
void StartChunkRead(StreamReader* self)
{
    if (IsReadPending(self) || !self->remaining) {
        return;
    }
    s32 length = MinInt(self->remaining, STREAM_CHUNK_SIZE);
    sptr dest = self->buffer;
    if (self->readyStart == dest) {
        dest += STREAM_CHUNK_SIZE;
    }
    self->pendingLength = length;
    self->pendingDest = dest;
    switch (self->sourceKind) {
    case STREAM_SOURCE_FILE:
        ReadFile(self->fileHandle, (void*)dest, length);
        break;
    case STREAM_SOURCE_DISC:
        // Whole sectors
        StartLowLevelDiscReadUntilAccepted(self->sector, (u32)(length + DISC_SECTOR_SIZE - 1) / DISC_SECTOR_SIZE, (void*)dest);
        break;
    }
}

// Whether a chunk is being read.
s32 IsReadPending(StreamReader* self)
{
    return self->pendingLength != 0;
}

// Whether the chunk being read has arrived, once the last one is used up. A read that failed is
// dropped, to be started again.
s32 PollChunkRead(StreamReader* self)
{
    s32 ready = 0;
    s32 failed = 0;
    if (self->readyLength == self->usedLength && IsReadPending(self)) {
        switch (self->sourceKind) {
        case STREAM_SOURCE_FILE: {
            u32 pending;
            failed = ControlFile(self->fileHandle, FILE_CONTROL_PENDING, &pending);
            ready = pending == 0;
            break;
        }
        case STREAM_SOURCE_DISC:
            ready = SyncDiscNCommand(DISC_SYNC_POLL) == 0;
            if (ready) {
                failed = GetDiscError();
            }
            break;
        }
    }
    if (failed) {
        self->pendingLength = 0;
        self->pendingDest = 0;
        ready = 0;
    }
    return ready;
}

// Makes the chunk that has arrived the ready one.
void CommitChunk(StreamReader* self)
{
    if (!PollChunkRead(self)) {
        return;
    }
    if (self->sourceKind == STREAM_SOURCE_DISC) {
        self->sector += self->pendingLength / DISC_SECTOR_SIZE;
    }
    self->remaining -= self->pendingLength;
    self->readyLength = self->pendingLength;
    self->readyStart = self->pendingDest;
    self->pendingLength = 0;
    self->pendingDest = 0;
    self->usedLength = 0;
}

// Keeps the stream going: takes the chunk that has arrived and starts the next one (for a file,
// starts first and then takes).
void PumpStreamReader(StreamReader* self)
{
    switch (self->sourceKind) {
    case STREAM_SOURCE_FILE:
        StartChunkRead(self);
        CommitChunk(self);
        break;
    case STREAM_SOURCE_DISC:
        CommitChunk(self);
        StartChunkRead(self);
        break;
    }
}

// Marks count more bytes of the ready chunk as used.
void ConsumeStreamBytes(StreamReader* self, s32 count)
{
    self->usedLength += count;
}

// Whether the object is of the class or of one under it.
s32 IsObjectOfKind(BaseObject* object, s32 classId)
{
    for (const ClassHead* head = &object->desc->head; head; head = head->parent) {
        if (head->id == classId) {
            return 1;
        }
    }
    return 0;
}

// Makes the object's list of custom properties, a root of the script collector, if it has none.
void EnsureCustomPropertyList(BaseObject* self)
{
    if (!self->customProperties) {
        self->customProperties = NewScriptBindingList();
        AddScriptRootBindingList(&g_scriptCollector, self->customProperties);
    }
}

// The id of the object's class.
void GetObjectClassId(BaseObject* self, s32* out)
{
    *out = self->desc->head.id;
}
