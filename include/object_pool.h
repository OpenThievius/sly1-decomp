// SPDX-License-Identifier: CC0-1.0
// Class 0x8C, the object pool (descriptor g_objectPoolClass, 0x170 bytes), a direct child of the root class 0x01, and
// no class under it. Written for this project from what retail's code does
// (matching/config/us/classes.tsv). Its own methods are InitObjectPool (init), UnregisterObjectPool (unregister),
// CopyObjectPool (copy), StartObjectPool (start) and ClearObjectPoolChoiceIfFlag (freeze); the functions
// LoadAnimatorBase..FindAnimatorCursor that the table lists after slot 27 take other objects (records
// and nodes of other classes) and are not this class's.
//
// Fields follow the root's and end at the descriptor's size; pads keep each at its retail offset.
#ifndef OBJECT_POOL_H
#define OBJECT_POOL_H

#include "base_object.h"
#include "placed_object.h"   // Vec4, Mat3, PlacedObject
#include "shapes.h"   // Quad16
#include "time_polynomial.h"
#include "value_range.h"

struct Quad16;
struct PointObject;       // class 0x7E (point_object.h)
struct TransformObject;   // class 0x73 (transform_object.h)
struct AimSpot;           // class 0x75 (transform_object.h)
struct ObjectPool;

// How an object pool aims its shot at the target (ObjectPoolTarget::aimMode, the mode
// ComputeObjectPoolTargetPoint reads). Only level data and scripts set it.
enum ObjectPoolAimMode {
    OBJECT_POOL_AIM_MODE_CURRENT = 0,   // at the target point as it is now
    OBJECT_POOL_AIM_MODE_LEAD = 1,      // where the target's frame will be after a lead time
    OBJECT_POOL_AIM_MODE_HOMING = 2,    // as LEAD, and the shot (class 0x3E) is handed the target's frame to follow
};

// ObjectPoolHeading::flags: which parts of the launch heading the record gives.
enum ObjectPoolHeadingFlag {
    OBJECT_POOL_HEADING_FLAG_PITCH = 0x1,   // the pitch, from the record or its objects
    OBJECT_POOL_HEADING_FLAG_YAW = 0x2,     // the yaw
    OBJECT_POOL_HEADING_FLAG_SPEED = 0x4,   // the record's speed in place of the shot's own
};

// ObjectPoolShare::role: the pool's place among the pools sharing one set of objects.
enum ObjectPoolShareRole {
    OBJECT_POOL_SHARE_ROLE_NONE = 0,    // not shared yet
    OBJECT_POOL_SHARE_ROLE_OWNER = 1,   // the original: sharers lists the copies' records
    OBJECT_POOL_SHARE_ROLE_SHARER = 2,  // a copy: sharers is the original
};

// The starting pose a shared pool saves for each entry's original object (SpawnObjectPoolCopies)
// and gives back to the object it launches (LaunchChosenPoolObject).
struct ObjectPoolPose {
    Vec4 pos;               // 0x00: PlacedObject::initialPos
    Vec4 angles;            // 0x10: PlacedObject::initialAngles
};

struct ObjectPoolShare;

// A sharer's link in its owner's list of sharers (ObjectPoolShare::sharers, whose link offset is
// this link's, 0x18): the next and the previous sharer's record (CopyObjectPool appends it,
// IsObjectPoolItemFree walks the list).
struct ObjectPoolShareLink {
    ObjectPoolShare* next;  // 0x00
    ObjectPoolShare* prev;  // 0x04
};

// 0x20 bytes: a record a pool shares with the pools copied from it (GetObjectPoolShare, CopyObjectPool).
struct ObjectPoolShare {
    ObjectPool* owner;      // 0x00: the pool
    s32 shared;             // 0x04: nonzero on a copy that shares its original's objects
    s32 role;               // 0x08: ObjectPoolShareRole
    ObjectPoolPose* savedPoses; // 0x0C: one per entry, allocated by SpawnObjectPoolCopies
    ObjectPoolPose* chosenPose; // 0x10: the saved pose of the chosen object's entry
    union {
        ObjectList sharers; // 0x14: the owner's list of its sharers' records
        struct {
            ObjectPool* original; // 0x14: a sharer's original
            ObjectPoolShareLink link; // 0x18: a sharer's link in its owner's list
        };
    };
};

typedef char check_ObjectPoolShare[sizeof(ObjectPoolShare) == 0x20 ? 1 : -1];

// ObjectPoolEntry::flags.
enum ObjectPoolEntryFlag {
    OBJECT_POOL_ENTRY_FLAG_KEEP = 0x1,      // a chosen object stays in the list (ChooseObjectPoolItem)
    OBJECT_POOL_ENTRY_FLAG_ENABLED = 0x2,   // the entry can be chosen from
};

// One entry of an object pool: an object found by id and the copies of it SpawnObjectPoolCopies makes.
struct ObjectPoolEntry {
    s32 id;                 // 0x00: the id of the object (AddObjectPoolEntry, SpawnObjectPoolCopies)
    s32 count;              // 0x04: the objects in use; SetObjectPoolEntryCount caps it at total
    PlacedObject** objects; // 0x08: the object and its copies (SpawnObjectPoolCopies: FindFirstObjectById, CreateObjectCopy)
    s32 total;              // 0x0C: the objects SpawnObjectPoolCopies made
    s32 flags;              // 0x10: ObjectPoolEntryFlag
};

typedef char check_ObjectPoolEntry[sizeof(ObjectPoolEntry) == 0x14 ? 1 : -1];

// The launch record of a pool (ObjectPool+0x60, cleared as 0x80 bytes), where its shots start: a
// point object's world position, an object's world frame, a placed object's worldRot and worldPos, or its
// own copy of both (GetObjectPoolLaunchTransform); and what a shot is given.
struct ObjectPoolLaunch {
    PointObject* pointObject;       // 0x00: class 0x7E (StartObjectPool),
    TransformObject* frameObject;   // 0x04: class 0x73, whose frame it takes,
    PlacedObject* placedObject;     // 0x08: or a placed object, whose frame and motion it takes
    u8 pad0C[0x10 - 0x0C];
    Vec4 pos;                       // 0x10: its own position and rotation (identity by default)
    Mat3 rot;                       // 0x20
    Vec4 velocity;                  // 0x50: the shot's velocity, preset or aimed (LaunchChosenPoolObject)
    Vec4 spin;                      // 0x60: the shot's spin when spinRange gives none
    ValueRange spinRange;           // 0x70: the size of a random spin, when its upper end is above 0
    f32 lifetime;                   // 0x78: the time after which a shot of class 0x3B blows at the latest (its blastTime; 5 s by default)
    u8 pad7C[0x80 - 0x7C];
};

typedef char check_ObjectPoolLaunch[sizeof(ObjectPoolLaunch) == 0x80 ? 1 : -1];

// The target record of a pool (ObjectPool+0xE0, cleared as 0x70 bytes): a point in the target's
// frame, or an aim spot's, and how to aim at it; the reach is a clamped quadratic of the distance
// to the target, and in the lead modes the lead time is one too (ComputeObjectPoolTargetPoint).
struct ObjectPoolTarget {
    PlacedObject* frameObject;      // 0x00: the target's frame (class 0x02),
    AimSpot* aimSpot;               // 0x04: or an aim spot (class 0x75): its parent's frame and its local point
    u8 pad08[0x10 - 0x08];
    Vec4 point;                     // 0x10: the target point, in the frame
    s32 aimMode;                    // 0x20: ObjectPoolAimMode
    u8 pad24[0x30 - 0x24];
    TimePolynomial reachPolynomial; // 0x30: the reach as a quadratic of the distance ((0, 1, 0) by default: the distance itself)
    u8 pad3C[0x40 - 0x3C];
    ValueRange reachRange;          // 0x40: the reach's clamp (0 to 20000 by default)
    u8 pad48[0x50 - 0x48];
    TimePolynomial leadPolynomial;  // 0x50: the lead time as a quadratic of the distance
    u8 pad5C[0x60 - 0x5C];
    ValueRange leadTime;            // 0x60: the lead time's clamp (its upper end the largest float by default)
    u8 pad68[0x70 - 0x68];
};

typedef char check_ObjectPoolTarget[sizeof(ObjectPoolTarget) == 0x70 ? 1 : -1];

// The heading record of a pool (ObjectPool+0x150): what its flags (ObjectPoolHeadingFlag) say
// comes from the record, with the object or collider whose rotation gives the yaw and pitch.
struct ObjectPoolHeading {
    u32 flags;                      // 0x00: ObjectPoolHeadingFlag
    f32 pitch;                      // 0x04
    f32 yaw;                        // 0x08
    f32 speed;                      // 0x0C
    TransformObject* object;        // 0x10: class 0x73, whose yaw and pitch it takes,
    PlacedObject* collider;         // 0x14: or a placed object's
};

typedef char check_ObjectPoolHeading[sizeof(ObjectPoolHeading) == 0x18 ? 1 : -1];

// Class 0x8C: a pool of objects placed in a level that its owner launches (a guard's projectiles,
// Muggshot's guns, Mz. Ruby's notes, the turret's shots) or spawns (the chicken hunt's birds):
// the entries it chooses from, where a shot starts (the launch record), what it aims at (the
// target record) and in which heading (the heading record). Ids from level data name the
// objects of the records (StartObjectPool).
struct ObjectPool : BaseObject {
    s32 entryCount;         // 0x34: the entries
    ObjectPoolEntry* entries; // 0x38
    ObjectPoolShare* share; // 0x3C: GetObjectPoolShare
    s32 holdsEntry;         // 0x40: 0 moves to the next enabled entry for each choice [inference: else it stays on entryIndex]
    s32 entryIndex;         // 0x44: the entry the last choice came from
    PlacedObject* chosenObject; // 0x48: the object chosen (ChooseObjectPoolItem); HasObjectPoolChoice tests it, ClearObjectPoolChoice clears it
    s32 launchSourceId;     // 0x4C: object ids from level data, -1 for none (InitObjectPool):
    s32 targetId;           // 0x50  StartObjectPool files each found object into its record
    s32 headingSourceId;    // 0x54
    s32 frameId;            // 0x58
    BaseObject* launchFrame; // 0x5C: the frame the whole launch is in, and the shot's
    ObjectPoolLaunch launch; // 0x60
    ObjectPoolTarget target; // 0xE0
    ObjectPoolHeading heading; // 0x150
    s32 idsResolved;        // 0x168: set once the ids are looked up
    u8 pad16C[0x170 - 0x16C];
};

typedef char check_ObjectPool[sizeof(ObjectPool) == 0x170 ? 1 : -1];

void InitObjectPool(ObjectPool* self);                  // init method
void UnregisterObjectPool(ObjectPool* self);            // unregister method
void CopyObjectPool(ObjectPool* self, ObjectPool* other); // copy method
void StartObjectPool(ObjectPool* self);                 // start method
void ClearObjectPoolChoiceIfFlag(ObjectPool* self, s32 flag); // freeze method

#endif
