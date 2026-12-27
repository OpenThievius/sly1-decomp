// SPDX-License-Identifier: CC0-1.0
// The security devices of the levels (security_device.cpp): the lasers, the searchlights and the floor
// sensors, which an alarm (alarm.h) takes as its devices.
//
// A device first runs in idle mode, where touching it is harmless but trips it, and so sets its alarm
// sounding. The alarm then switches all its devices to alarm mode: each that is on goes out, comes on again
// with its alarm look, and now burns or shocks Sly. When the alarm goes idle, the devices that wait for it
// go back to idle mode; when its boxes are broken, every device is shut down.
#ifndef SECURITY_DEVICE_H
#define SECURITY_DEVICE_H

#include "collider.h"
struct BufferedStream;
struct PlayingSound; // playing_sound.h

struct SecurityDevice;
struct Alarm;
struct MaterialAnimator;
struct PathCurveObject;
struct AnimationPlayer;
struct EffectSpawner;   // effect_spawner.h

// A device comes on, waits armed, is tripped and goes out; in alarm mode it takes the same four steps
// as states of their own.
enum SecurityDeviceState {
    SECURITY_DEVICE_STATE_NONE = -1,
    SECURITY_DEVICE_STATE_BEGIN = 0,
    SECURITY_DEVICE_STATE_ARMED = 1,
    SECURITY_DEVICE_STATE_TRIPPED = 2,
    SECURITY_DEVICE_STATE_ENDING = 3,
    SECURITY_DEVICE_STATE_ALARM_BEGIN = 4,
    SECURITY_DEVICE_STATE_ALARM_ARMED = 5,
    SECURITY_DEVICE_STATE_ALARM_TRIPPED = 6,
    SECURITY_DEVICE_STATE_ALARM_ENDING = 7,
    SECURITY_DEVICE_STATE_OFF = 8,
};

enum SecurityAlarmMode {
    SECURITY_ALARM_MODE_IDLE = 0,
    SECURITY_ALARM_MODE_SOUNDING = 1,
};

// The steps of a searchlight tripped in alarm mode.
enum SearchlightZapStep {
    SEARCHLIGHT_ZAP_STEP_NONE = -1,
    SEARCHLIGHT_ZAP_STEP_SHRINK = 0,    // the light shrinks to its thinnest
    SEARCHLIGHT_ZAP_STEP_BEAM = 1,      // a beam to Sly, who is burned as it starts; its end at the light runs up to him
    SEARCHLIGHT_ZAP_STEP_GROW = 2,      // the light grows back
};

typedef void (*SecurityDeviceFn)(SecurityDevice* self);
typedef void (*SecurityDeviceStateChoiceFn)(SecurityDevice* self, s32* state);
typedef void (*SecurityDeviceModeFn)(SecurityDevice* self, s32 mode);
typedef void (*SecurityDeviceAlarmFn)(SecurityDevice* self, Alarm* alarm);

struct SecurityDeviceDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    SecurityDeviceStateChoiceFn chooseNextState; // looks for what trips the device
    SecurityDeviceModeFn setAlarmMode;  // sets the mode and arms the device
    SecurityDeviceFn shutDown;          // the alarm was disabled, or a script asks for it
    SecurityDeviceFn switchToAlarm;     // the alarm began to sound
    SecurityDeviceAlarmFn setAlarm;
    SecurityDeviceModeFn enterState;
};

struct SecurityDevice : Collider {
    Alarm* alarm;           // the alarm it sets sounding
    s32 alarmMode;          // SecurityAlarmMode
    s32 state;              // SecurityDeviceState
    f32 stateStartTime;     // when the state was entered
    s32 initialState;       // SECURITY_DEVICE_STATE_NONE to wait for the alarm to arm it
    ObjectIdList acceptedObjectIds; // the objects and classes that trip it, and those it ignores
    ObjectIdList excludedObjectIds;
    ObjectIdList acceptedClassIds;
    ObjectIdList excludedClassIds;
    s32 acceptsAll;         // everything trips it
    f32 beginDuration;      // how long it takes to come on
    f32 endDuration;        // how long it takes to go out
    s32 keptOff;            // its alarm was disabled: it does not come on again
    PlayingSound* sound;
    AnimationPlayer* heldTrack; // the track it rides, stopped while Sly is hurt
    f32 heldTrackSpeed;     // the speed that track had

    const SecurityDeviceDescriptor* descriptor() const { return (const SecurityDeviceDescriptor*)desc; }
};

// An effect shown where an object cuts a laser beam in alarm mode.
struct LaserCutEffect {
    EffectSpawner* spawner;
    s32 needsLockedBody;    // only for an object with Collider::lockedToBody
};

#define LASER_CUT_EFFECT_SLOT_COUNT 5
#define LASER_CUT_EFFECT_CAPACITY 4     // the slots PostLoadLaser fills at most

struct LaserBeam {
    PathCurveObject* curveObject; // the path it runs along
    f32 fullLength;
    f32 drawnLength;        // the length last drawn while on, from which it shrinks as the laser goes out
    Collider* cutBy;        // the object that cuts it
    Vec4 cutPoint;
    s32 cutSegment;         // the segment of the path the cut is on
    s32 cutEffectCount;
    LaserCutEffect cutEffects[LASER_CUT_EFFECT_SLOT_COUNT];
};

#define LASER_BEAM_CAPACITY 16

struct Laser;
struct LaserListLink {
    Laser* next;
    Laser* prev;
};

// A laser: beams that run along path curves.
struct Laser : SecurityDevice {
    s32 testsPlayerAlone;   // 1, a laser that only Sly trips tests him alone, not all that is around its beams
    s32 beamCount;
    LaserBeam beams[LASER_BEAM_CAPACITY];
    s32 maxBeamPoints;      // the points of its longest beam
    PlacedObject* idleBeamObject; // what its beams are drawn with, in idle mode and in alarm mode
    PlacedObject* alarmBeamObject;
    f32 alarmEndDuration;   // how long it takes to go out in alarm mode
    LaserListLink laserLink; // its link in World::lasers
    s32 inList;             // it is in that list
    f32 nextTraceTime;
    s32 watchesPlayerOnly;  // only Sly trips it
    f32 fade;               // 0 to 1, the share of their length the beams reach at most
    f32 fadeRate;           // the change of fade a second
};

// A searchlight. Its collider is the cone of light, along its x axis.
struct Searchlight : SecurityDevice {
    Collider* alarmModel;   // the light as drawn in alarm mode; itself by default
    PlacedObject* zapBeamObject; // what the zap's beam is drawn with
    s32 zapStep;            // SearchlightZapStep
    f32 zapStepStartTime;
    f32 shrinkDuration;
    f32 beamDuration;
    f32 growDuration;
    u8 reserved[4];
};

enum FrameRangeMode {
    FRAME_RANGE_MODE_LOOP = 0,
    FRAME_RANGE_MODE_PING_PONG = 1,
};

#define FRAME_RANGE_NONE (-1)

// The frames a floor sensor steps through in a state.
struct FrameRange {
    s32 first;              // first and last are both FRAME_RANGE_NONE for no frames
    s32 last;
    f32 duration;           // how long one pass takes
    s32 mode;               // FrameRangeMode
};

// An electronic floor sensor of A Rocky Start and Boneyard Casino. It shocks whoever touches it
// in alarm mode, and may come on and go out by itself.
struct FloorSensor : SecurityDevice {
    FrameRange armedFrames;
    FrameRange alarmFrames; // armed in alarm mode
    FrameRange offFrames;   // coming on and off
    s32 blinkFrame;         // the frame it blinks to as it goes out, FRAME_RANGE_NONE for none
    f32 blinkRate;          // how many times a second it changes between the two frames
    f32 armedDuration;      // how long it stays armed; negative for as long as nothing switches it
    f32 restartDelay;       // how long it stays off
    MaterialAnimator* frameAnimator; // shows the frames
    f32 armedStartTime;     // when it was last armed
    s32 tripped;            // it was tripped since it came on, and trips no more
    u8 reserved[4];
};

typedef char check_SecurityDeviceDescriptor[sizeof(SecurityDeviceDescriptor) == 0x148 ? 1 : -1];
typedef char check_SecurityDevice[sizeof(SecurityDevice) == 0x5D0 ? 1 : -1];
typedef char check_LaserBeam[sizeof(LaserBeam) == 0x50 ? 1 : -1];
typedef char check_Laser[sizeof(Laser) == 0xB10 ? 1 : -1];
typedef char check_Searchlight[sizeof(Searchlight) == 0x5F0 ? 1 : -1];
typedef char check_FrameRange[sizeof(FrameRange) == 0x10 ? 1 : -1];
typedef char check_FloorSensor[sizeof(FloorSensor) == 0x620 ? 1 : -1];

#endif
