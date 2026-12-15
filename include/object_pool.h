// SPDX-License-Identifier: CC0-1.0
// Class 0x8C, the object pool (descriptor g_objectPoolClass, 0x170 bytes), a direct child of the root class 0x01, and
// no class under it. Written for this project from what the game's code does. Its own methods are InitObjectPool (init), UnregisterObjectPool (unregister),
// CopyObjectPool (copy), StartObjectPool (start) and ClearObjectPoolChoiceIfFlag (freeze); the functions
// LoadAnimatorBase..FindAnimatorCursor that the table lists after slot 27 take other objects (records
// and nodes of other classes) and are not this class's.
//
// Fields follow the root's and end at the descriptor's size; pads keep each at its offset.
#ifndef OBJECT_POOL_H
#define OBJECT_POOL_H

#include "base_object.h"
#include "placed_object.h"   // Vec4, Mat3, PlacedObject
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
    OBJECT_POOL_SHARE_ROLE_OWNER = 1,   // the prototype: sharers lists the copies' records
    OBJECT_POOL_SHARE_ROLE_SHARER = 2,  // a copy: sharers is the prototype
};

// The starting pose a shared pool saves for each entry's prototype object (SpawnObjectPoolCopies)
// and gives back to the object it launches (LaunchChosenPoolObject).
struct ObjectPoolPose {
    Vec4 pos;               // PlacedObject::initialPos
    Vec4 angles;            // PlacedObject::initialAngles
};

struct ObjectPoolShare;

// A sharer's link in its owner's list of sharers (ObjectPoolShare::sharers, whose link offset is
// this link's, 0x18): the next and the previous sharer's record (CopyObjectPool appends it,
// IsObjectPoolItemFree walks the list).
struct ObjectPoolShareLink {
    ObjectPoolShare* next;
    ObjectPoolShare* prev;
};

// 0x20 bytes: a record a pool shares with the pools copied from it (GetObjectPoolShare, CopyObjectPool).
struct ObjectPoolShare {
    ObjectPool* owner;      // the pool
    s32 shared;             // nonzero on a copy that shares its prototype's objects
    s32 role;               // ObjectPoolShareRole
    ObjectPoolPose* savedPoses; // one per entry, allocated by SpawnObjectPoolCopies
    ObjectPoolPose* chosenPose; // the saved pose of the chosen object's entry
    union {
        ObjectList sharers; // the owner's list of its sharers' records
        struct {
            ObjectPool* prototype; // a sharer's prototype pool
            ObjectPoolShareLink link; // a sharer's link in its owner's list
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
    s32 id;                 // the id of the object (AddObjectPoolEntry, SpawnObjectPoolCopies)
    s32 count;              // the objects in use; SetObjectPoolEntryCount caps it at total
    PlacedObject** objects; // the object and its copies (SpawnObjectPoolCopies: FindFirstObjectById, CreateObjectCopy)
    s32 total;              // the objects SpawnObjectPoolCopies made
    s32 flags;              // ObjectPoolEntryFlag
};

typedef char check_ObjectPoolEntry[sizeof(ObjectPoolEntry) == 0x14 ? 1 : -1];

// The launch record of a pool (ObjectPool+0x60, cleared as 0x80 bytes), where its shots start: a
// point object's world position, an object's world frame, a placed object's worldRot and worldPos, or its
// own copy of both (GetObjectPoolLaunchTransform); and what a shot is given.
struct ObjectPoolLaunch {
    PointObject* pointObject;       // class 0x7E (StartObjectPool),
    TransformObject* frameObject;   // class 0x73, whose frame it takes,
    PlacedObject* placedObject;     // or a placed object, whose frame and motion it takes
    u8 placedObjectPadding[4];
    Vec4 pos;                       // its own position and rotation (identity by default)
    Mat3 rot;
    Vec4 velocity;                  // the shot's velocity, preset or aimed (LaunchChosenPoolObject)
    Vec4 spin;                      // the shot's spin when spinRange gives none
    ValueRange spinRange;           // the size of a random spin, when its upper end is above 0
    f32 lifetime;                   // the time after which a shot of class 0x3B blows at the latest (its blastTime; 5 s by default)
    u8 lifetimePadding[4];
};

typedef char check_ObjectPoolLaunch[sizeof(ObjectPoolLaunch) == 0x80 ? 1 : -1];

// The target record of a pool (ObjectPool+0xE0, cleared as 0x70 bytes): a point in the target's
// frame, or an aim spot's, and how to aim at it; the reach is a clamped quadratic of the distance
// to the target, and in the lead modes the lead time is one too (ComputeObjectPoolTargetPoint).
struct ObjectPoolTarget {
    PlacedObject* frameObject;      // the target's frame (class 0x02),
    AimSpot* aimSpot;               // or an aim spot (class 0x75): its parent's frame and its local point
    u8 aimSpotPadding[8];
    Vec4 point;                     // the target point, in the frame
    s32 aimMode;                    // ObjectPoolAimMode
    u8 aimModePadding[12];
    TimePolynomial reachPolynomial; // the reach as a quadratic of the distance ((0, 1, 0) by default: the distance itself)
    u8 reachPolynomialPadding[4];
    ValueRange reachRange;          // the reach's clamp (0 to 20000 by default)
    u8 reachRangePadding[8];
    TimePolynomial leadPolynomial;  // the lead time as a quadratic of the distance
    u8 leadPolynomialPadding[4];
    ValueRange leadTime;            // the lead time's clamp (its upper end the largest float by default)
    u8 leadTimePadding[8];
};

typedef char check_ObjectPoolTarget[sizeof(ObjectPoolTarget) == 0x70 ? 1 : -1];

// The heading record of a pool (ObjectPool+0x150): what its flags (ObjectPoolHeadingFlag) say
// comes from the record, with the object or collider whose rotation gives the yaw and pitch.
struct ObjectPoolHeading {
    u32 flags;                      // ObjectPoolHeadingFlag
    f32 pitch;
    f32 yaw;
    f32 speed;
    TransformObject* object;        // class 0x73, whose yaw and pitch it takes,
    PlacedObject* collider;         // or a placed object's
};

typedef char check_ObjectPoolHeading[sizeof(ObjectPoolHeading) == 0x18 ? 1 : -1];

// Class 0x8C: a pool of objects placed in a level that its owner launches (a guard's projectiles,
// Muggshot's guns, Mz. Ruby's notes, the turret's shots) or spawns (the chicken hunt's birds):
// the entries it chooses from, where a shot starts (the launch record), what it aims at (the
// target record) and in which heading (the heading record). Ids from level data name the
// objects of the records (StartObjectPool).
struct ObjectPool : BaseObject {
    s32 entryCount;         // the entries
    ObjectPoolEntry* entries;
    ObjectPoolShare* share; // GetObjectPoolShare
    s32 holdsEntry;         // 0 moves to the next enabled entry for each choice [inference: else it stays on entryIndex]
    s32 entryIndex;         // the entry the last choice came from
    PlacedObject* chosenObject; // the object chosen (ChooseObjectPoolItem); HasObjectPoolChoice tests it, ClearObjectPoolChoice clears it
    s32 launchSourceId;     // object ids from level data, -1 for none (InitObjectPool):
    s32 targetId;           // StartObjectPool files each found object into its record
    s32 headingSourceId;
    s32 frameId;
    BaseObject* launchFrame; // the frame the whole launch is in, and the shot's
    ObjectPoolLaunch launch;
    ObjectPoolTarget target;
    ObjectPoolHeading heading;
    s32 idsResolved;        // set once the ids are looked up
    u8 idsResolvedPadding[4];
};

typedef char check_ObjectPool[sizeof(ObjectPool) == 0x170 ? 1 : -1];

#endif
