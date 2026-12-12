// SPDX-License-Identifier: CC0-1.0
// Class 0x28 (descriptor g_switchClass, 0x890 bytes), the switch: a collider that turns on and off
// by kind (SwitchKind): slid between point markers, turned on a hinge between rotation markers
// (a lever), pressed by an object touching it, struck by an attack, or pulled by Sly swinging on
// its hook. Its zone record at +0x554 (TriggerZoneRecord) does what the switch drives: turning on
// plays the clips it lists on their objects (a door's or gate's opening, for one [inference]),
// sends state walkers to their on states and steps a step sequence; turning off plays the other
// side's clips and sends the walkers to their off states. Four lists of ids and kinds say which
// objects press it (PassesSwitchFilters). The trigger volume (class 0x29, zone_collider.h) embeds
// the same record. Written for this project from what retail's code does
// (matching/config/us/classes.tsv; src/game/zone_collider.cpp).
#ifndef TRIGGER_ZONE_H
#define TRIGGER_ZONE_H

#include "collider.h"
#include "walker_target_entry.h"
struct BufferedStream;
struct HookSpot;

// Up to sixteen values, counted (AppendToObjectQueue appends).
struct IdQueue {
    s32 count;              // 0x00
    s32 values[16];         // 0x04
};

// The objects queued for one side of the zone (AppendToQueuedObjects appends, func_0013EDC8 runs them).
struct ZoneObjectQueue {
    s32 count;              // 0x00
    BaseObject* values[16]; // 0x04
};

// The ids one side of the zone has seen and the objects queued for it.
struct ZoneSideRecord {
    IdQueue seen;           // 0x00: IsObjectInIdList looks an object up in it
    ZoneObjectQueue queued; // 0x44: AppendToQueuedObjects appends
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

// The zone record (0x1CC bytes) the switch and the trigger volume embed, at +0x554 in 0x28 (and
// +0x5C0 in 0x29): what turning on (side 0) and off (side 1) does. Its helpers take the record's
// address.
struct TriggerZoneRecord {
    u8 pad00[4];
    Collider* owner;        // 0x04: the switch or volume it is in (CollectZoneChildren)
    ZoneSideRecord pairs[2]; // 0x08, 0x90: the clips each side plays (ZONE_SIDE_ACTIVATE, ZONE_SIDE_DEACTIVATE)
    f32 clipSpeed;          // 0x118: the speed the zone plays its clips at (FindOrCreateSeekedAnimationPlayer's speed, RunZoneRecordEntries)
    s32 persistent;         // 0x11C: set, activating sets its flag-table bit, and a reload activates it again (StartZoneRecord)
    s32 flagIndex;          // 0x120: an index of the table at g_flagTable (TakeFlagTableIndex)
    f32 stamp;              // 0x124: the clock when the mode changed (g_gameTime)
    f32 duration;           // 0x128: how long it stays done (ZONE_MODE_DONE) before it resets; negative, for good
    s32 mode;               // 0x12C: a ZoneMode; SetZoneMode changes it
    u8 pad130[4];
    s32 silent;             // 0x134: set, activating plays no sound
    s32 reversed;           // 0x138: non-zero reverses the direction (RunZoneRecordEntries)
    s32 staysActive;        // 0x13C: set, activating leaves it on instead of done
    s32 sequenceId;         // 0x140: the step sequence activating triggers and deactivating resets; -1 at set-up
    u8 pad144[4];
    s32 walkerTargetCount;  // 0x148: the entries of walkerTargets (UpsertKeyedEntry)
    WalkerTargetEntry walkerTargets[8]; // 0x14C: objects' state walkers and their on and off states (SetGatheredWalkerTargets)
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

struct Switch : Collider {
    s32 kind;               // 0x550: a SwitchKind, what turns it on and off (UpdateSwitch)
    TriggerZoneRecord zone; // 0x554
    s32 countIdsIn;         // 0x720: ids an object must have, if any (PassesSwitchFilters); AddSwitchIncludedId appends
    s32 idsIn[8];           // 0x724
    s32 countIdsOut;        // 0x744: ids it must not have; AddSwitchExcludedId appends
    s32 idsOut[8];          // 0x748
    s32 countKindsIn;       // 0x768: kinds it must be, if any; AddSwitchIncludedKind appends
    s32 kindsIn[8];         // 0x76C
    s32 countKindsOut;      // 0x78C: kinds it must not be; AddSwitchExcludedKind appends
    s32 kindsOut[8];        // 0x790
    s32 targetIndex;        // 0x7B0: the end a slider or lever springs toward: 0 off, 1 on (StepSwitch)
    s32 slidePointCount;    // 0x7B4: the number of slidePoints
    u8 pad7B8[0x7C0 - 0x7B8];
    union {
        SwitchSlidePoint slidePoints[8]; // 0x7C0: a slider's points, the off end first (AddSwitchSlidePoint inserts)
        struct {
            u8 pad7C0[0x7E0 - 0x7C0];
            s32 leverRotationCount; // 0x7E0: a lever's rotations
            u8 pad7E4[0x7F0 - 0x7E4];
            ZoneRotationEntry leverRotations[2]; // 0x7F0: a lever's rotations, the off end first (StartSwitch reads the last one's rows)
        };
    };
    Vec4 testPoint;         // 0x850: a lever's: the up axis picked by the hinge axis, times 100 (StartSwitch):
                            //        the point, in the switch's frame, its limits are tested at
    Vec4 firstLimitNormal;  // 0x860: the normal of the limit at the first point (a contact of kind 10 is
                            //        made along it when the switch is past it): a slider's: the unit line
                            //        through the points; a lever's: a row of the last rotation
                            //        (StartSwitch); negated so that it faces away from secondLimitNormal
    Vec4 secondLimitNormal; // 0x870: the same at the second point: a slider's: -firstLimitNormal; a lever's:
                            //        the next row (StartSwitch)
    HookSpot* hook;         // 0x880: the last hook (class 0x76) among its children (StartSwitch); a hook switch is on while the player swings on it (Player::swingHook, UpdateSwitch), and its done time waits while he does
    u8 pad884[0x890 - 0x884];
};

typedef char check_Zone28[sizeof(TriggerZoneRecord) == 0x1CC ? 1 : -1];
typedef char check_Switch[sizeof(Switch) == 0x890 ? 1 : -1];

void InitSwitch(Switch* self);                          // slot 0
void CopySwitch(Switch* self, Switch* src);        // slot 9
void LoadSwitch(Switch* self, BufferedStream* stream);  // slot 10
void StepSwitch(Switch* self, f32 t);                   // slot 28
void UpdateSwitch(Switch* self, f32 dt);                // slot 17
s32 HandleSwitchEvent(Switch* self, ObjectEvent* ev);   // slot 45 (handleEvent)

#endif
