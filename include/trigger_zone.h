// SPDX-License-Identifier: CC0-1.0
// Class 0x28 (descriptor g_triggerZoneClass, 0x890 bytes): a collision trigger. A zone record at +0x554
// (TriggerZoneRecord: the objects that set it off, a mode, a clock) and four lists of ids and kinds that
// say which objects count (PassesTriggerFilters); mode 4 is the last, then the state follows
// (slot 17, UpdateTriggerZone). Written for this project from what retail's code does
// (matching/config/us/classes.tsv).
#ifndef TRIGGER_ZONE_H
#define TRIGGER_ZONE_H

#include "collider.h"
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

// The zone record (0x1CC bytes) the zone classes embed, at +0x554 in 0x28 (and +0x5C0 in the
// class that LoadZoneCollider loads): its helpers take the record's address.
struct TriggerZoneRecord {
    u8 pad00[4];
    Collider* owner;        // 0x04: the object it is in (CollectZoneChildren)
    ZoneSideRecord pairs[2]; // 0x08, 0x90
    f32 clipSpeed;          // 0x118: the speed the zone plays its clips at (FindOrCreateSeekedAnimationPlayer's speed, RunZoneRecordEntries)
    s32 persistent;         // 0x11C
    s32 flagIndex;          // 0x120: an index of the table at g_flagTable (TakeFlagTableIndex)
    f32 stamp;              // 0x124: the clock when the mode changed (g_gameTime)
    f32 duration;           // 0x128
    s32 mode;               // 0x12C: SetZoneMode changes it
    u8 pad130[4];
    s32 silent;             // 0x134
    s32 reversed;           // 0x138: non-zero reverses the direction (RunZoneRecordEntries)
    s32 staysActive;        // 0x13C
    s32 sequenceId;         // 0x140: -1 at set-up
    u8 pad144[4];
    s32 targetEntryCount;           // 0x148: the entries of targetEntries (UpsertKeyedEntry)
    u8 targetEntries[0x80];         // 0x14C
};

struct __attribute__((aligned(16))) TriggerZoneQuad {
    s32 a, b, c, d;
};

// A rotation a turning zone moves between (FindLargestEntryIndex measures it).
struct ZoneRotationEntry {
    Mat3 rot;
};
typedef char check_ZoneRotationEntry[sizeof(ZoneRotationEntry) == 0x30 ? 1 : -1];

struct TriggerZone : Collider {
    s32 state;              // 0x550: 0 and 1 test the hit, 2 and 4 end it, 3 waits (UpdateTriggerZone)
    TriggerZoneRecord zone; // 0x554
    s32 countIdsIn;         // 0x720: ids an object must have, if any (PassesTriggerFilters); AddIncludedId appends
    s32 idsIn[8];           // 0x724
    s32 countIdsOut;        // 0x744: ids it must not have; AddExcludedId appends
    s32 idsOut[8];          // 0x748
    s32 countKindsIn;       // 0x768: kinds it must be, if any; AddIncludedKind appends
    s32 kindsIn[8];         // 0x76C
    s32 countKindsOut;      // 0x78C: kinds it must not be; AddExcludedKind appends
    s32 kindsOut[8];        // 0x790
    s32 chosenIndex;        // 0x7B0: the entry chosen
    s32 quadCount;          // 0x7B4: the number of quads
    u8 pad7B8[0x7C0 - 0x7B8];
    union {
        TriggerZoneQuad quads[8];    // 0x7C0: state 0's records (AddTriggerZoneQuad inserts)
        struct {
            u8 pad7C0[0x7E0 - 0x7C0];
            s32 rotationCount;   // 0x7E0: state 1's entries
            u8 pad7E4[0x7F0 - 0x7E4];
            ZoneRotationEntry entries[2];     // 0x7F0: rotations (StartTriggerZone reads the last one's rows)
        };
    };
    Vec4 testPoint;         // 0x850: state 1: the up axis picked by the zone's facing, times 100 (StartTriggerZone):
                            //        the point, in the zone's frame, its limits are tested at
    Vec4 firstLimitNormal;  // 0x860: the normal of the limit at the first point (a contact of kind 10 is
                            //        made along it when the object is past it): state 0: the unit line
                            //        through the quads; state 1: a row of the last rotation
                            //        (StartTriggerZone); negated so that it faces away from secondLimitNormal
    Vec4 secondLimitNormal; // 0x870: the same at the second point: state 0: -firstLimitNormal; state 1:
                            //        the next row (StartTriggerZone)
    HookSpot* hook;         // 0x880: the last hook (class 0x76) among its children (StartTriggerZone); modes 2 and 4 test that the player swings on it (Player::boundObject, UpdateTriggerZone)
    u8 pad884[0x890 - 0x884];
};

typedef char check_Zone28[sizeof(TriggerZoneRecord) == 0x1CC ? 1 : -1];
typedef char check_TriggerZone[sizeof(TriggerZone) == 0x890 ? 1 : -1];

void InitTriggerZone(TriggerZone* self);                          // slot 0
void CopyTriggerZone(TriggerZone* self, TriggerZone* src);        // slot 9
void LoadTriggerZone(TriggerZone* self, BufferedStream* stream);  // slot 10
void StepTriggerZone(TriggerZone* self, f32 t);                   // slot 28
void UpdateTriggerZone(TriggerZone* self, f32 dt);                // slot 17
s32 HandleTriggerZoneEvent(TriggerZone* self, ObjectEvent* ev);   // slot 45 (handleEvent)

#endif
