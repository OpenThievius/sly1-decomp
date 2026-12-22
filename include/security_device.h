// SPDX-License-Identifier: CC0-1.0
// SecurityDevice (descriptor g_securityDeviceClass, 0x5D0 bytes), the security device: a collidable
// object with a small state machine (its state, the time it was entered at stateStartTime, a
// descriptor hook that picks the next state) that an alarm (alarm.h) takes as one of
// its devices; and the three classes under it: 0x31 (g_laserClass, 0xB10 bytes), the laser, whose
// beams run along path curves; 0x32 (g_searchlightClass, 0x5F0 bytes), the searchlight; and 0x33
// (g_floorSensorClass, 0x620 bytes), the floor sensor, three frame ranges and a blink.
//
// A device runs in one of two modes. In idle mode (states 0 to 3) touching it is harmless: an
// accepted object (Sly) trips it, which sets its alarm sounding. The alarm then switches every
// device to alarm mode (switchToAlarm): the device ends its idle run and begins again in states 4
// to 7, drawn with its alarm look, and now burns or shocks Sly. When the alarm goes idle again it
// sets the devices whose initialState is -1 (those that wait for the alarm to arm them) to idle
// mode (setAlarmMode); the others stay in alarm mode. When its alarm boxes are broken it shuts
// every device down (shutDown).
//
// Their fields follow Collider's and end at the size the descriptor gives; the pads keep every
// field at its offset.
#ifndef SECURITY_DEVICE_H
#define SECURITY_DEVICE_H

#include "collider.h"
struct BufferedStream;

struct SecurityDevice;
struct Alarm;
struct MaterialAnimator;
struct PathCurveObject;
struct AnimationPlayer;
struct EffectSpawner;   // effect_spawner.h

// SecurityDevice::state. A device comes on over beginDuration, waits armed for an accepted object,
// is tripped by one, and goes out over its end duration; in alarm mode (alarmMode set) it runs
// the same four steps as states 4 to 7. Off is the resting state it restarts from (a laser
// leaves the level instead).
enum SecurityDeviceState {
    SECURITY_DEVICE_STATE_NONE = -1,            // at set-up; a device whose initialState is -1 stays here until its alarm arms it
    SECURITY_DEVICE_STATE_BEGIN = 0,
    SECURITY_DEVICE_STATE_ARMED = 1,
    SECURITY_DEVICE_STATE_TRIPPED = 2,          // entering it from armed sets the alarm sounding (EnterSecurityDeviceState)
    SECURITY_DEVICE_STATE_ENDING = 3,
    SECURITY_DEVICE_STATE_ALARM_BEGIN = 4,
    SECURITY_DEVICE_STATE_ALARM_ARMED = 5,
    SECURITY_DEVICE_STATE_ALARM_TRIPPED = 6,    // the device burns or shocks Sly
    SECURITY_DEVICE_STATE_ALARM_ENDING = 7,
    SECURITY_DEVICE_STATE_OFF = 8,
};

// SecurityDevice::alarmMode, set by the setAlarmMode method: which run of states the device goes
// through.
enum SecurityAlarmMode {
    SECURITY_ALARM_MODE_IDLE = 0,       // BEGIN to ENDING; the alarm going idle sets it (placed_object.cpp)
    SECURITY_ALARM_MODE_SOUNDING = 1,   // ALARM_BEGIN to ALARM_ENDING; the alarm sounding sets it (switchToAlarm)
};

// Searchlight::zapStep, the steps of a searchlight's alarm-tripped state: the light shrinks
// to its thinnest, its beam reaches out to Sly (who is burned as it starts), then the light grows
// back and the searchlight is alarm-armed again.
enum SearchlightZapStep {
    SEARCHLIGHT_ZAP_STEP_NONE = -1,
    SEARCHLIGHT_ZAP_STEP_SHRINK = 0,
    SEARCHLIGHT_ZAP_STEP_BEAM = 1,
    SEARCHLIGHT_ZAP_STEP_GROW = 2,
};

typedef void (*SecurityDeviceFn)(SecurityDevice* self);
typedef void (*SecurityDeviceStateChoiceFn)(SecurityDevice* self, s32* state);
typedef void (*SecurityDeviceModeFn)(SecurityDevice* self, s32 mode);
typedef void (*SecurityDeviceAlarmFn)(SecurityDevice* self, Alarm* alarm);

// SecurityDevice's descriptor: Collider's slots, then six more (chooseNextState is empty in
// 0x30). The alarm calls setAlarmMode to setAlarm (placed_object.cpp).
struct SecurityDeviceDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    SecurityDeviceStateChoiceFn chooseNextState; // pick the next state: look for what trips the device (TraceLaserBeams, SpotPlayerInSearchlight, DetectFloorSensorTouch)
    SecurityDeviceModeFn setAlarmMode;  // set the mode and arm the device (SetLaserAlarmMode, ...); the alarm going idle sets mode 0 on the devices whose initialState is -1
    SecurityDeviceFn shutDown;          // go to the states that time out into off (ShutDownLaser, ...); the alarm disabled
    SecurityDeviceFn switchToAlarm;     // end the idle run and set alarm mode (SwitchLaserToAlarm, ...); the alarm sounding
    SecurityDeviceAlarmFn setAlarm;     // keep the alarm (SecurityDevice::alarm; SetSecurityDeviceAlarm; ResolveAlarmObjects)
    SecurityDeviceModeFn enterState;    // enter a state (EnterSecurityDeviceState and its subclasses')
};

struct SecurityDevice : Collider {
    Alarm* alarm;    // the alarm the device belongs to (setAlarm); tripping the device sets it sounding
    s32 alarmMode;          // a SecurityAlarmMode; SECURITY_ALARM_MODE_IDLE at set-up
    s32 state;              // a SecurityDeviceState, -1 at set-up
    f32 stateStartTime;     // the time the state was entered
    s32 initialState;       // the state enterState is called with when the device starts; -1 waits for the alarm to arm it (ResetAlarmDevices)
    ObjectIdList acceptedObjectIds; // object ids that trip it (AddSecurityDeviceAcceptedObjectId)
    ObjectIdList excludedObjectIds; // object ids it ignores (AddSecurityDeviceExcludedObjectId)
    ObjectIdList acceptedClassIds; // class ids that trip it (AddSecurityDeviceAcceptedClassId)
    ObjectIdList excludedClassIds; // class ids it ignores (AddSecurityDeviceExcludedClassId)
    s32 acceptsAll;         // when set, every object is accepted (IsObjectInAcceptLists)
    f32 beginDuration;      // how long the device takes to come on
    f32 endDuration;        // how long it takes to go out
    s32 keptOff;            // set when the device is shut down by its alarm being disabled just then: off, it does not begin again (searchlight, floor sensor)
    PlayingSound* sound;    // a sound (StartSoundEffect starts it, StopSoundRecord stops it)
    AnimationPlayer* heldTrack; // the track the device rides, stopped while Sly is hurt (StopTrackPlayer)
    f32 heldTrackSpeed;     // that track's speed, given back once he recovers

    const SecurityDeviceDescriptor* descriptor() const { return (const SecurityDeviceDescriptor*)desc; }
};

// A laser beam's cut effect: an effect spawner child of the laser (copied for every beam after
// the first) that the beam holds at the point where an object cuts it in alarm mode.
struct LaserCutEffect {
    EffectSpawner* spawner; // the effect spawner
    s32 needsLockedBody;    // the spawner's id is 0x289: only a body flagged COLLIDER_FLAG_LOCKED_TO_BODY holds it
};

// A laser beam's cut effects: the slots it has, and the most PostLoadLaser fills.
#define LASER_CUT_EFFECT_SLOT_COUNT 5
#define LASER_CUT_EFFECT_CAPACITY 4

// A laser beam: the path curve it runs along and where an object cut it.
struct LaserBeam {
    PathCurveObject* curveObject; // the path curve object (kind 0) the beam runs along
    f32 fullLength;         // the curve's length, the beam's at full reach (ComputeLaserBeamReach)
    f32 drawnLength;        // the length last drawn while on, from which the endings shrink it
    Collider* cutBy;        // the object that cut the beam at the last trace (TraceLaserBeams), or 0
    Vec4 cutPoint;          // where it cut the beam
    s32 cutSegment;         // index of the curve segment it cut
    s32 cutEffectCount;
    LaserCutEffect cutEffects[LASER_CUT_EFFECT_SLOT_COUNT]; // at most LASER_CUT_EFFECT_CAPACITY are filled (PostLoadLaser)
};

// The beams a laser holds (Laser::beams).
#define LASER_BEAM_CAPACITY 16

// 0x31, the laser: up to 16 beams, traced once every 1/30 s (the lasers of the world staggered
// over it, list World::lasers, link listNext).
struct Laser : SecurityDevice {
    s32 sensesPlayer;       // loaded (property 0x28C); 1, its line's segments are tested against the player unless he is invisible (TraceLaserBeams)
    s32 beamCount;
    LaserBeam beams[LASER_BEAM_CAPACITY];
    s32 maxBeamPoints;      // the point count of its longest curve, the size of the point buffers
    PlacedObject* idleBeamObject; // the beam object drawn in idle mode (states 0 to 3)
    PlacedObject* alarmBeamObject; // the beam object drawn in alarm mode (states 4 to 7)
    f32 alarmEndDuration;   // how long the beams take to go out in alarm mode
    Laser* listNext;   // the link in the world's list World::lasers
    u8 reserved2[4];
    s32 inList;             // 1 while it is in the list
    f32 nextStepTime;       // when it next traces its beams
    s32 watchesPlayerOnly;  // only the player is accepted (IsSoleAcceptedObject): the beams are traced against him alone
    f32 fade;               // 1.0 at set-up; caps the beams' reach
    f32 fadeRate;           // added to the fade each second (SetLaserFadeInTime, SetLaserFadeOutTime)
};

// 0x32, the searchlight: its light is the collider, a shape along its x axis scaled across (y and z) as it
// comes on, goes out and zaps. Two objects it resolves at start (g_searchlightLinks: alarmModel and
// zapBeamObject), the zap's step (zapStep, EnterSearchlightZapStep) and the steps' three times.
struct Searchlight : SecurityDevice {
    Collider* alarmModel;   // the object drawn in alarm mode (link 0x28C); the searchlight itself by default
    PlacedObject* zapBeamObject; // the object the zap's beam to the player is drawn with (DrawBeamBetweenPoints, link 0x28D); the world's keyed object 11 by default
    s32 zapStep;            // a SearchlightZapStep, -1 at set-up
    f32 zapStepStartTime;   // the time it was entered
    f32 shrinkDuration;     // how long the light takes to shrink to its thinnest
    f32 beamDuration;       // how long the beam takes to reach Sly
    f32 growDuration;       // how long the light takes to grow back
    u8 reserved[4];
};

// A range of a floor sensor's frames (SetFloorSensorFrame): the first and the last, the time it
// takes, and how it loops (0 around, 1 back and forth).
struct FrameRange {
    s32 first;              // -1 at set-up
    s32 last;               // -1 at set-up
    f32 duration;
    s32 mode;
};

// 0x33, the floor sensor (Bentley's "electronic floor sensors"; the levels place them in A Rocky
// Start and Boneyard Casino only): a part that an accepted body touching it trips. It stays
// armed for armedDuration, blinks out over its end duration (where touching it trips nothing),
// stays off for restartDelay and comes on again, showing a frame range of its own in each state.
struct FloorSensor : SecurityDevice {
    FrameRange armedFrames; // shown while armed
    FrameRange alarmFrames; // shown while alarm-armed
    FrameRange offFrames;   // shown while beginning and off
    s32 blinkFrame;         // the frame the endings alternate with the armed range; -1 at set-up
    f32 blinkRate;          // blinks a second in the endings
    f32 armedDuration;      // how long it stays armed before blinking out; negative, until its alarm switches it to alarm mode (SwitchFloorSensorToAlarm)
    f32 restartDelay;       // how long it stays off before coming on again
    MaterialAnimator* frameAnimator; // the frame-run animator of PlacedObjectModel::animators that SetFloorSensorFrame steps
    f32 armedStartTime;     // when the armed state it left began, for the endings' blink
    s32 tripped;            // set by a trip, which leaves it armed (EnterFloorSensorState); a tripped sensor trips no more until it has been off or, when it has no armed time of its own, is switched to alarm mode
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
