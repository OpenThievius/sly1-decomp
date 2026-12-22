// SPDX-License-Identifier: CC0-1.0
// Switch (0x890 bytes): a collider that turns on and off by its kind (SwitchKind) and drives other
// objects through its trigger: a door opens, a guard's walker changes state, a scene starts.
//
// Trigger, which the trigger volume (trigger_volume.h) holds too, is the on and off state and what
// each change of it does.
#ifndef SWITCH_H
#define SWITCH_H

#include "collider.h"
#include "walker_target_entry.h"
struct Animation;
struct BufferedStream;
struct HookSpot;

#define TRIGGER_CLIP_CAPACITY 16
#define TRIGGER_WALKER_TARGET_CAPACITY 8

struct TriggerIdList {
    s32 count;
    s32 values[TRIGGER_CLIP_CAPACITY];
};

struct TriggerClipList {
    s32 count;
    BaseObject* values[TRIGGER_CLIP_CAPACITY]; // Animation objects
};

// The clips one side of a trigger plays: the ids the level lists, and the objects found for them.
struct TriggerClips {
    TriggerIdList ids;
    TriggerClipList clips;
};

// Trigger::sides.
enum TriggerSide {
    TRIGGER_SIDE_ON = 0,        // played on turning on
    TRIGGER_SIDE_OFF = 1,       // played on turning off
    TRIGGER_SIDE_COUNT = 2,
};

// Trigger::mode (SetTriggerMode).
enum TriggerMode {
    TRIGGER_MODE_UNSET = -1,    // before the first SetTriggerMode
    TRIGGER_MODE_OFF = 0,
    TRIGGER_MODE_ON = 1,        // reached from off, turns the trigger on
    TRIGGER_MODE_DONE = 2,      // turned on; resets after Trigger::duration
    TRIGGER_MODE_FROZEN = 3,    // only a script changes it
    TRIGGER_MODE_RESETTING = 4, // a switch on its way back to off or on
};

struct Trigger {
    u8 reserved[4];
    Collider* owner;        // the switch or volume it is in
    TriggerClips sides[TRIGGER_SIDE_COUNT];
    f32 clipSpeed;          // the speed its clips play at
    s32 persistent;         // set, it stays on across reloads (StartTrigger)
    s32 flagIndex;          // its flag-table bit: turned on, when persistent
    f32 modeSince;          // the clock when the mode was set
    f32 duration;           // the seconds it stays done; negative, for good
    s32 mode;               // a TriggerMode
    u8 modeReserved[4];
    s32 silent;             // set, turning on plays no sound
    s32 reversed;           // set, a clip starts from the end it plays away from, not from where it is
    s32 staysOn;            // set, turning on leaves it on instead of done
    s32 sequenceId;         // the step sequence turning on starts and turning off resets, or OBJECT_ID_NONE
    u8 sequenceReserved[4];
    s32 walkerTargetCount;
    WalkerTarget walkerTargets[TRIGGER_WALKER_TARGET_CAPACITY];
};

// Switch::kind: what turns a switch on. The game's levels place the last three.
enum SwitchKind {
    SWITCH_KIND_SLIDER = 0,         // pushed along a line of point markers; on at the second one
    SWITCH_KIND_LEVER = 1,          // turned on a hinge between two rotation markers; on at the second one
    SWITCH_KIND_PRESSURE_PLATE = 2, // on while an object that passes its filters touches it
    SWITCH_KIND_STRUCK = 3,         // turned on by an attack
    SWITCH_KIND_HOOK = 4,           // on while Sly swings on its hook
};

#define SWITCH_FILTER_CAPACITY 8        // each of the four lists of a pressure plate's filters
#define SWITCH_SLIDE_POINT_CAPACITY 8

struct Switch : Collider {
    s32 kind;               // a SwitchKind
    Trigger trigger;
    // What may press a pressure plate (PassesSwitchFilters). A list of what counts, when it has
    // entries, takes the place of the list of what does not.
    s32 includedIdCount;
    s32 includedIds[SWITCH_FILTER_CAPACITY];
    s32 excludedIdCount;
    s32 excludedIds[SWITCH_FILTER_CAPACITY];
    s32 includedKindCount;
    s32 includedKinds[SWITCH_FILTER_CAPACITY];
    s32 excludedKindCount;
    s32 excludedKinds[SWITCH_FILTER_CAPACITY];
    s32 targetIndex;        // the end a slider or lever springs toward: 0 off, 1 on
    s32 slidePointCount;
    u8 slideReserved[8];
    union {
        Vec4 slidePoints[SWITCH_SLIDE_POINT_CAPACITY]; // a slider's points in its parent's frame, the off end first
        struct {
            u8 leverReserved[32];
            s32 leverRotationCount;
            u8 leverCountReserved[12];
            Mat3 leverRotations[2]; // a lever's rotations in its parent's frame, the off end first
        };
    };
    // The two planes that stop a slider at its end points and a lever at its end rotations
    // (RebuildSwitchLimitContacts), their normals facing away from each other.
    Vec4 testPoint;         // the point of a lever tested against them, in its own frame
    Vec4 firstLimitNormal;
    Vec4 secondLimitNormal;
    HookSpot* hook;         // a hook switch's hook
};

typedef char check_Trigger[sizeof(Trigger) == 0x1CC ? 1 : -1];
typedef char check_Switch[sizeof(Switch) == 0x890 ? 1 : -1];

#endif
