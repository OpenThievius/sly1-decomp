// SPDX-License-Identifier: CC0-1.0
// Switch (descriptor g_switchClass, 0x890 bytes), the switch: a collider that turns on and off
// by kind (SwitchKind): slid between point markers, turned on a hinge between rotation markers (a
// lever), pressed by an object touching it, struck by an attack, or pulled by Sly swinging on its
// hook. Its zone record (zone, a TriggerZoneRecord) does what the switch drives: turning on plays
// the clips it lists on their objects (a door's or gate's opening, for one [inference]), sends
// state walkers to their on states and steps a step sequence; turning off plays the other side's
// clips and sends the walkers to their off states. Four lists of ids and kinds say which objects
// press it (PassesSwitchFilters). The trigger volume (trigger_volume.h) embeds the same
// record.
#ifndef SWITCH_H
#define SWITCH_H

#include "collider.h"
#include "walker_target_entry.h"
struct BufferedStream;
struct HookSpot;

#define ZONE_QUEUE_CAPACITY 16      // IdQueue and ZoneObjectQueue
#define ZONE_TARGET_CAPACITY 8      // TriggerZoneRecord::walkerTargets

// Up to sixteen values, counted (AppendToObjectQueue appends).
struct IdQueue {
    s32 count;
    s32 values[ZONE_QUEUE_CAPACITY];
};

// The objects queued for one side of the zone (AppendToQueuedObjects appends, a function of the zone code runs them).
struct ZoneObjectQueue {
    s32 count;
    BaseObject* values[ZONE_QUEUE_CAPACITY];
};

// The ids one side of the zone has seen and the objects queued for it.
struct ZoneSideRecord {
    IdQueue seen;           // IsObjectInIdList looks an object up in it
    ZoneObjectQueue queued; // AppendToQueuedObjects appends
};

// TriggerZoneRecord::pairs: the clips each side runs (RunZoneRecordEntries's mode).
enum ZoneSide {
    ZONE_SIDE_ACTIVATE = 0,
    ZONE_SIDE_DEACTIVATE = 1,
};

// TriggerZoneRecord::mode (SetZoneMode).
enum ZoneMode {
    ZONE_MODE_UNSET = -1,                   // before the first SetZoneMode
    ZONE_MODE_OFF = 0,
    ZONE_MODE_ON = 1,                       // going from off to on activates the record
    ZONE_MODE_DONE = 2,                     // activated; times out after duration
    ZONE_MODE_FROZEN = 3,                   // nothing changes it [inference: set by a script]
    ZONE_MODE_RESETTING = 4,                // goes back to off or on by where the zone stands
};

// The zone record (0x1CC bytes) the switch and the trigger volume embed (Switch::zone,
// TriggerVolume::zone): what turning on (side 0) and off (side 1) does. Its helpers take the
// record's address.
struct TriggerZoneRecord {
    u8 reserved[4];
    Collider* owner;        // the switch or volume it is in (CollectZoneChildren)
    ZoneSideRecord pairs[2]; // the clips each side plays (ZONE_SIDE_ACTIVATE, ZONE_SIDE_DEACTIVATE)
    f32 clipSpeed;          // the speed the zone plays its clips at (FindOrCreateSeekedAnimationPlayer's speed, RunZoneRecordEntries)
    s32 persistent;         // set, activating sets its flag-table bit, and a reload activates it again (StartZoneRecord)
    s32 flagIndex;          // an index of the table at g_flagTable (TakeFlagTableIndex)
    f32 stamp;              // the clock when the mode changed (g_gameTime)
    f32 duration;           // how long it stays done (ZONE_MODE_DONE) before it resets; negative, for good
    s32 mode;               // a ZoneMode; SetZoneMode changes it
    u8 modeReserved[4];
    s32 silent;             // set, activating plays no sound
    s32 reversed;           // non-zero reverses the direction (RunZoneRecordEntries)
    s32 staysActive;        // set, activating leaves it on instead of done
    s32 sequenceId;         // the step sequence activating triggers and deactivating resets; -1 at set-up
    u8 sequenceReserved[4];
    s32 walkerTargetCount;  // the entries of walkerTargets (UpsertKeyedEntry)
    WalkerTargetEntry walkerTargets[ZONE_TARGET_CAPACITY]; // objects' state walkers and their on and off states (SetGatheredWalkerTargets)
};

// A slider's point marker position (its parent's frame).
struct __attribute__((aligned(16))) SwitchSlidePoint {
    s32 a, b, c, d;
};

// A rotation a lever turns between (FindNearestSwitchLeverRotation measures it).
struct ZoneRotationEntry {
    Mat3 rot;
};
typedef char check_ZoneRotationEntry[sizeof(ZoneRotationEntry) == 0x30 ? 1 : -1];

// Switch::kind: what turns a switch on and off (UpdateSwitch).
enum SwitchKind {
    SWITCH_KIND_SLIDER = 0,                 // slides between point markers; on at the second one
    SWITCH_KIND_LEVER = 1,                  // turns on a hinge between rotation markers; on at the second one
    SWITCH_KIND_PRESSURE_PLATE = 2,         // on while an object that passes the filters touches it [inference: a pressure plate]
    SWITCH_KIND_STRUCK = 3,                 // on when an event (an attack) reaches it (HandleSwitchEvent); off again after its done time
    SWITCH_KIND_HOOK = 4,                   // on while Sly swings on its hook
};

// The ids and kinds each of a switch's filters holds (Switch::idsIn, idsOut, kindsIn, kindsOut),
// and the points a slider holds (Switch::slidePoints).
#define SWITCH_FILTER_CAPACITY 8
#define SWITCH_SLIDE_POINT_CAPACITY 8

struct Switch : Collider {
    s32 kind;               // a SwitchKind, what turns it on and off (UpdateSwitch)
    TriggerZoneRecord zone;
    s32 countIdsIn;         // ids an object must have, if any (PassesSwitchFilters); AddSwitchIncludedId appends
    s32 idsIn[SWITCH_FILTER_CAPACITY];
    s32 countIdsOut;        // ids it must not have; AddSwitchExcludedId appends
    s32 idsOut[SWITCH_FILTER_CAPACITY];
    s32 countKindsIn;       // kinds it must be, if any; AddSwitchIncludedKind appends
    s32 kindsIn[SWITCH_FILTER_CAPACITY];
    s32 countKindsOut;      // kinds it must not be; AddSwitchExcludedKind appends
    s32 kindsOut[SWITCH_FILTER_CAPACITY];
    s32 targetIndex;        // the end a slider or lever springs toward: 0 off, 1 on (StepSwitch)
    s32 slidePointCount;    // the number of slidePoints
    u8 slideReserved[8];
    union {
        SwitchSlidePoint slidePoints[SWITCH_SLIDE_POINT_CAPACITY]; // a slider's points, the off end first (AddSwitchSlidePoint inserts)
        struct {
            u8 leverReserved[32];
            s32 leverRotationCount; // a lever's rotations
            u8 leverCountReserved[12];
            ZoneRotationEntry leverRotations[2]; // a lever's rotations, the off end first (StartSwitch reads the last one's rows)
        };
    };
    Vec4 testPoint;         // a lever's: the up axis picked by the hinge axis, times 100 (StartSwitch):
                            //        the point, in the switch's frame, its limits are tested at
    Vec4 firstLimitNormal;  // the normal of the limit at the first point (a contact of kind 10 is
                            //        made along it when the switch is past it): a slider's: the unit line
                            //        through the points; a lever's: a row of the last rotation
                            //        (StartSwitch); negated so that it faces away from secondLimitNormal
    Vec4 secondLimitNormal; // the same at the second point: a slider's: -firstLimitNormal; a lever's:
                            //        the next row (StartSwitch)
    HookSpot* hook;         // the last hook (HookSpot) among its children (StartSwitch); a hook switch is on while the player swings on it (Player::swingHook, UpdateSwitch), and its done time waits while he does
};

typedef char check_Zone28[sizeof(TriggerZoneRecord) == 0x1CC ? 1 : -1];
typedef char check_Switch[sizeof(Switch) == 0x890 ? 1 : -1];

#endif
