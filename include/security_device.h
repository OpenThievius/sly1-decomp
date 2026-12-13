// SPDX-License-Identifier: CC0-1.0
// Class 0x30 (descriptor g_securityDeviceClass, 0x5D0 bytes), the security device: a collidable object
// with a small state machine (a state at +0x558, the time it was entered at +0x55C, a descriptor
// hook that picks the next state) that an alarm (class 0x2F, state_trigger.h) takes as one of its
// devices; and the three classes under it: 0x31 (g_laserClass, 0xB10 bytes), the laser, whose
// beams run along path curves; 0x32 (g_searchlightClass, 0x5F0 bytes), the searchlight; and 0x33
// (g_floorSensorClass, 0x620 bytes), the floor sensor [inference], three frame ranges and a blink.
// Written for this project from what retail's code does (matching/config/us/classes.tsv;
// src/game/security_device.cpp).
//
// A device runs in one of two modes. In idle mode (states 0 to 3) touching it is harmless: an
// accepted object (Sly) trips it, which sets its alarm sounding. The alarm then switches every
// device to alarm mode (switchToAlarm): the device ends its idle run and begins again in states 4
// to 7, drawn with its alarm look, and now burns or shocks Sly. When the alarm goes idle again it
// sets the devices whose initialState is -1 (those that wait for the alarm to arm them) to idle
// mode (setAlarmMode); the others stay in alarm mode. When its alarm boxes are broken it shuts
// every device down (shutDown).
//
// Their fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset.
#ifndef SECURITY_DEVICE_H
#define SECURITY_DEVICE_H

#include "collider.h"
struct BufferedStream;

struct SecurityDevice;
struct Alarm;
struct CursorAnimator;
struct PathCurveObject;

// The track player FindTrackPlayer returns (an AnimationPlayer, attachment.h), as StopTrackPlayer
// and UpdateSecurityDevice reach into it: its speed, held and zeroed (as an integer) while the player
// is in state 4, then given back.
struct TrackPlayer {
    u8 pad00[0x18];
    union {
        s32 w;
        f32 f;
    } speed;                // 0x18: AnimationPlayer::speed
};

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

// Searchlight::zapStep, the steps of a searchlight's alarm-tripped state: the light shrinks
// to its thinnest, its beam reaches out to Sly (who is burned as it starts), then the light grows
// back and the searchlight is alarm-armed again.
enum SearchlightZapStep {
    SEARCHLIGHT_ZAP_STEP_NONE = -1,
    SEARCHLIGHT_ZAP_STEP_SHRINK = 0,
    SEARCHLIGHT_ZAP_STEP_BEAM = 1,
    SEARCHLIGHT_ZAP_STEP_GROW = 2,
};

// Class 0x30's descriptor: 0x03's slots, then six more (slot n at 0x10 + 4n; slot 72 is empty in
// 0x30). The alarm calls slots 73 to 76 (placed_object.cpp).
struct SecurityDeviceDescriptor : ColliderDescriptor {
    void (*chooseNextState)(SecurityDevice* self, s32* state);  // 0x130: slot 72, pick the next state: look for what trips the device (TraceLaserBeams, SpotPlayerInSearchlight, DetectFloorSensorTouch)
    void (*setAlarmMode)(SecurityDevice* self, s32 alarmMode);  // 0x134: slot 73, set the mode and arm the device (SetLaserAlarmMode, ...); the alarm going idle sets mode 0 on the devices whose initialState is -1
    void (*shutDown)(SecurityDevice* self);                     // 0x138: slot 74, go to the states that time out into off (ShutDownLaser, ...); the alarm disabled
    void (*switchToAlarm)(SecurityDevice* self);                // 0x13C: slot 75, end the idle run and set alarm mode (SwitchLaserToAlarm, ...); the alarm sounding
    void (*setAlarm)(SecurityDevice* self, Alarm* alarm); // 0x140: slot 76, keep the alarm at +0x550 (SetSecurityDeviceAlarm; ResolveAlarmObjects)
    void (*enterState)(SecurityDevice* self, s32 state);        // 0x144: slot 77, enter a state (EnterSecurityDeviceState and its subclasses')
};

struct SecurityDevice : Collider {
    Alarm* alarm;    // 0x550: the alarm the device belongs to (setAlarm); tripping the device sets it sounding
    s32 alarmMode;          // 0x554: 0 idle (states 0 to 3), 1 alarm (states 4 to 7); 0 at set-up
    s32 state;              // 0x558: a SecurityDeviceState, -1 at set-up
    f32 stateStartTime;     // 0x55C: the time the state was entered
    s32 initialState;       // 0x560: the state enterState is called with when the device starts; -1 waits for the alarm to arm it (ResetAlarmDevices)
    ObjectIdList acceptedObjectIds; // 0x564: object ids that trip it (AddSecurityDeviceAcceptedObjectId)
    ObjectIdList excludedObjectIds; // 0x578: object ids it ignores (AddSecurityDeviceExcludedObjectId)
    ObjectIdList acceptedClassIds; // 0x58C: class ids that trip it (AddSecurityDeviceAcceptedClassId)
    ObjectIdList excludedClassIds; // 0x5A0: class ids it ignores (AddSecurityDeviceExcludedClassId)
    s32 acceptsAll;         // 0x5B4: when set, every object is accepted (IsObjectInAcceptLists)
    f32 beginDuration;      // 0x5B8: how long the device takes to come on
    f32 endDuration;        // 0x5BC: how long it takes to go out
    s32 keptOff;            // 0x5C0: set when the device is shut down by its alarm being disabled just then: off, it does not begin again (searchlight, floor sensor)
    PlayingSound* sound;    // 0x5C4: a sound (StartSoundEffect starts it, StopSoundRecord stops it)
    TrackPlayer* heldTrack; // 0x5C8: the track the device rides, stopped while Sly is hurt (StopTrackPlayer)
    f32 heldTrackSpeed;     // 0x5CC: that track's speed, given back once he recovers

    const SecurityDeviceDescriptor* desc30() const { return (const SecurityDeviceDescriptor*)desc; }
};

// A laser beam's cut effect: an effect spawner child of the laser (copied for every beam after
// the first) that the beam holds at the point where an object cuts it in alarm mode.
struct LaserCutEffect {
    BaseObject* spawner;    // 0x00: the effect spawner
    s32 needsLockedBody;    // 0x04: the spawner's id is 0x289: only a body flagged COLLIDER_FLAG_LOCKED_TO_BODY holds it
};

// A laser beam: the path curve it runs along and where an object cut it.
struct LaserBeam {
    PathCurveObject* curveObject; // 0x00: the path curve object (kind 0) the beam runs along
    f32 fullLength;         // 0x04: the curve's length, the beam's at full reach (ComputeLaserBeamReach)
    f32 drawnLength;        // 0x08: the length last drawn while on, from which the endings shrink it
    Collider* cutBy;        // 0x0C: the object that cut the beam at the last trace (TraceLaserBeams), or 0
    Vec4 cutPoint;          // 0x10: where it cut the beam
    s32 cutSegment;         // 0x20: index of the curve segment it cut
    s32 cutEffectCount;     // 0x24
    LaserCutEffect cutEffects[5]; // 0x28: at most four are filled (PostLoadLaser)
};

// 0x31, the laser: up to 16 beams, traced once every 1/30 s (the lasers of the world staggered
// over it, list at +0x1CA8, link at 0xAF0).
struct Laser : SecurityDevice {
    s32 sensesPlayer;       // 0x5D0: loaded (property 0x28C); 1, its line's segments are tested against the player unless he is invisible (TraceLaserBeams)
    s32 beamCount;          // 0x5D4
    u8 pad5D8[0x5E0 - 0x5D8];
    LaserBeam beams[16]; // 0x5E0
    s32 maxBeamPoints;      // 0xAE0: the point count of its longest curve, the size of the point buffers
    PlacedObject* idleBeamObject; // 0xAE4: the beam object drawn in idle mode (states 0 to 3)
    PlacedObject* alarmBeamObject; // 0xAE8: the beam object drawn in alarm mode (states 4 to 7)
    f32 alarmEndDuration;   // 0xAEC: how long the beams take to go out in alarm mode
    Laser* listNext;   // 0xAF0: the link in the world's list at +0x1CA8
    u8 padAF4[0xAF8 - 0xAF4];
    s32 inList;             // 0xAF8: 1 while it is in the list
    f32 nextStepTime;       // 0xAFC: when it next traces its beams
    s32 watchesPlayerOnly;  // 0xB00: only the player is accepted (IsSoleAcceptedObject): the beams are traced against him alone
    f32 fade;               // 0xB04: 1.0 at set-up; caps the beams' reach
    f32 fadeRate;           // 0xB08: added to the fade each second (SetLaserFadeInTime, SetLaserFadeOutTime)
    u8 padB0C[0xB10 - 0xB0C];
};

// 0x32, the searchlight: its light is the collider, a shape along its x axis scaled across (y and z) as it
// comes on, goes out and zaps. Two objects it resolves at start (g_searchlightLinks: +0x5D0 and
// +0x5D4), the zap's step at +0x5D8 (EnterSearchlightZapStep) and the steps' three times.
struct Searchlight : SecurityDevice {
    Collider* alarmModel;   // 0x5D0: the object drawn in alarm mode (link 0x28C); the searchlight itself by default
    PlacedObject* zapBeamObject; // 0x5D4: the object the zap's beam to the player is drawn with (DrawBeamBetweenPoints, link 0x28D); the world's keyed object 11 by default
    s32 zapStep;            // 0x5D8: a SearchlightZapStep, -1 at set-up
    f32 zapStepStartTime;   // 0x5DC: the time it was entered
    f32 shrinkDuration;     // 0x5E0: how long the light takes to shrink to its thinnest
    f32 beamDuration;       // 0x5E4: how long the beam takes to reach Sly
    f32 growDuration;       // 0x5E8: how long the light takes to grow back
    u8 pad5EC[0x5F0 - 0x5EC];
};

// A range of a floor sensor's frames (SetFloorSensorFrame): the first and the last, the time it
// takes, and how it loops (0 around, 1 back and forth).
struct FrameRange {
    s32 first;              // 0x00: -1 at set-up
    s32 last;               // 0x04: -1 at set-up
    f32 duration;           // 0x08
    s32 mode;               // 0x0C
};

// 0x33, the floor sensor [inference: from the lit frames it shows on a cycle and the shock it
// gives when touched in alarm mode]: a part that an accepted body touching it trips. It stays
// armed for armedDuration, blinks out over its end duration (where touching it trips nothing),
// stays off for restartDelay and comes on again, showing a frame range of its own in each state.
struct FloorSensor : SecurityDevice {
    FrameRange armedFrames; // 0x5D0: shown while armed
    FrameRange alarmFrames; // 0x5E0: shown while alarm-armed
    FrameRange offFrames;   // 0x5F0: shown while beginning and off
    s32 blinkFrame;         // 0x600: the frame the endings alternate with the armed range; -1 at set-up
    f32 blinkRate;          // 0x604: blinks a second in the endings
    f32 armedDuration;      // 0x608: how long it stays armed before blinking out; negative, until its alarm switches it to alarm mode (SwitchFloorSensorToAlarm)
    f32 restartDelay;       // 0x60C: how long it stays off before coming on again
    CursorAnimator* frameAnimator; // 0x610: the frame-run animator of PlacedObject's list at 0x280 that SetFloorSensorFrame steps
    f32 armedStartTime;     // 0x614: when the armed state it left began, for the endings' blink
    s32 tripped;            // 0x618: set by a trip, which leaves it armed (EnterFloorSensorState); a tripped sensor trips no more until it has been off or, when it has no armed time of its own, is switched to alarm mode
    u8 pad61C[0x620 - 0x61C];
};

typedef char check_Desc30[sizeof(SecurityDeviceDescriptor) == 0x148 ? 1 : -1];
typedef char check_SecurityDevice[sizeof(SecurityDevice) == 0x5D0 ? 1 : -1];
typedef char check_LaserBeam[sizeof(LaserBeam) == 0x50 ? 1 : -1];
typedef char check_Laser[sizeof(Laser) == 0xB10 ? 1 : -1];
typedef char check_Searchlight[sizeof(Searchlight) == 0x5F0 ? 1 : -1];
typedef char check_FrameRange[sizeof(FrameRange) == 0x10 ? 1 : -1];
typedef char check_FloorSensor[sizeof(FloorSensor) == 0x620 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitSecurityDevice(SecurityDevice* self);                            // 0x30's init
void UpdateSecurityDevice(SecurityDevice* self, f32 dt);                  // 0x30's update
void SetSecurityDeviceAlarm(SecurityDevice* self, void* value);          // 0x30's alarm setter
void EnterSecurityDeviceState(SecurityDevice* self, s32 state);           // 0x30's state entry
void InitLaser(Laser* self);                              // 0x31's init
void LoadLaser(Laser* self, BufferedStream* stream);      // 0x31's load
void StartLaser(Laser* self);                      // 0x31's start
void UpdateLaser(Laser* self, f32 dt);                    // 0x31's update
void SetLaserFrozen(Laser* self, s32 p);           // 0x31's freeze
void SetLaserAlarmMode(Laser* self, s32 flag);                 // 0x31's alarm-mode setter
void ShutDownLaser(Laser* self);                        // 0x31's shut-down
void SwitchLaserToAlarm(Laser* self);                            // 0x31's switch to alarm
void EnterLaserState(Laser* self, s32 state);             // 0x31's state entry
void InitSearchlight(Searchlight* self);                    // 0x32's init
void StartSearchlight(Searchlight* self);                   // 0x32's start
void UpdateSearchlight(Searchlight* self, f32 dt);          // 0x32's update
s32 TestSearchlightIgnoresContact();                            // 0x32's contact-ignore test
void SetSearchlightAlarmMode(Searchlight* self, s32 flag);       // 0x32's alarm-mode setter
void ShutDownSearchlight(Searchlight* self);              // 0x32's shut-down
void SwitchSearchlightToAlarm(Searchlight* self);                  // 0x32's switch to alarm
void EnterSearchlightState(Searchlight* self, s32 state);   // 0x32's state entry
void InitFloorSensor(FloorSensor* self);                            // 0x33's init
void StartFloorSensor(FloorSensor* self);                           // 0x33's start
void UpdateFloorSensor(FloorSensor* self, f32 dt);                  // 0x33's update
void SetFloorSensorAlarmMode(FloorSensor* self, s32 flag);               // 0x33's alarm-mode setter
void ShutDownFloorSensor(FloorSensor* self);                      // 0x33's shut-down
void SwitchFloorSensorToAlarm(FloorSensor* self);                          // 0x33's switch to alarm
void EnterFloorSensorState(FloorSensor* self, s32 state);           // 0x33's state entry

#endif
