// SPDX-License-Identifier: CC0-1.0
// ObjectPool: a pool of objects placed in a level that its owner throws or shoots (a guard's
// projectiles, Muggshot's guns, Mz. Ruby's notes, a turret's shots) or lets out (the chicken hunt's
// birds). It chooses a free object from its entries and launches it: from where, at what and with
// what heading are records of their own, which the level fills in with values or with the ids of
// objects to follow.
#ifndef OBJECT_POOL_H
#define OBJECT_POOL_H

#include "base_object.h"
#include "placed_object.h"
#include "quadratic_curve.h"
#include "value_range.h"

struct PointObject;     // point_object.h
struct TransformObject; // transform_object.h
struct AimSpot;
struct ObjectPool;

// Where a pool's shot is aimed (ObjectPoolTarget::aimMode).
enum ObjectPoolAimMode {
    OBJECT_POOL_AIM_MODE_CURRENT = 0,   // at where the target is now
    OBJECT_POOL_AIM_MODE_LEAD = 1,      // at where the target will be when the shot gets there
    OBJECT_POOL_AIM_MODE_HOMING = 2,    // the same, and a homing shot follows the target
};

// Which parts of a shot's heading the heading record gives; the target gives the rest.
enum ObjectPoolHeadingFlag {
    OBJECT_POOL_HEADING_FLAG_PITCH = 0x1,   // the pitch
    OBJECT_POOL_HEADING_FLAG_YAW = 0x2,     // the yaw
    OBJECT_POOL_HEADING_FLAG_SPEED = 0x4,   // the speed
};

// A pool's place among the pools that share one set of objects.
enum ObjectPoolShareRole {
    OBJECT_POOL_SHARE_ROLE_NONE = 0,    // not shared yet
    OBJECT_POOL_SHARE_ROLE_OWNER = 1,   // the pool the others were copied from
    OBJECT_POOL_SHARE_ROLE_SHARER = 2,  // a copy
};

// The initial pose of an entry's object, given back to each object launched from a shared pool.
struct ObjectPoolPose {
    Vec4 pos;
    Vec4 angles;
};

struct ObjectPoolShare;

// A sharer's link in its owner's list of sharers.
struct ObjectPoolShareLink {
    ObjectPoolShare* next;
    ObjectPoolShare* prev;
};

// What a pool shares with the pools copied from it, a record for each: guards made from one another
// throw the same set of objects.
struct ObjectPoolShare {
    ObjectPool* owner;      // the pool the record is of
    s32 shared;             // whether the pool shares its objects with its copies
    s32 role;               // ObjectPoolShareRole
    ObjectPoolPose* savedPoses; // one for each entry
    ObjectPoolPose* chosenPose; // the one of the chosen object's entry
    union {
        ObjectList sharers; // the owner's: its sharers' records
        struct {
            ObjectPool* prototype; // a sharer's: the pool it was copied from
            ObjectPoolShareLink link;
        };
    };
};

typedef char check_ObjectPoolShare[sizeof(ObjectPoolShare) == 0x20 ? 1 : -1];

// ObjectPoolEntry::flags.
enum ObjectPoolEntryFlag {
    OBJECT_POOL_ENTRY_FLAG_KEEP = 0x1,      // a chosen object stays in the entry, to be launched again
    OBJECT_POOL_ENTRY_FLAG_ENABLED = 0x2,   // objects can be chosen from the entry
};

// An entry of a pool: an object of the level and its copies.
struct ObjectPoolEntry {
    s32 id;                 // the object's id
    s32 count;              // the objects in use, total or fewer
    PlacedObject** objects; // the object and its copies
    s32 total;              // all the objects there are
    s32 flags;              // ObjectPoolEntryFlag bits
};

typedef char check_ObjectPoolEntry[sizeof(ObjectPoolEntry) == 0x14 ? 1 : -1];

// Where a pool's shots start: at the point object, in the frame of the frame object or of the placed
// object, or at a position and rotation of its own; and what a shot is given.
struct ObjectPoolLaunch {
    PointObject* pointObject;       // gives the position
    TransformObject* frameObject;   // gives the position and rotation
    PlacedObject* placedObject;     // gives the position, the rotation and the motion
    Vec4 pos;
    Mat3 rot;
    Vec4 velocity;                  // the shot's velocity, set by the level or aimed at the target
    Vec4 spin;                      // the shot's spin, when spinRange gives none
    ValueRange spinRange;           // the size of a random spin; none while its upper end is 0
    f32 lifetime;                   // the longest time until an explosive shot goes off; 0 for no limit
};

typedef char check_ObjectPoolLaunch[sizeof(ObjectPoolLaunch) == 0x80 ? 1 : -1];

// What a pool aims at: a point in the target object's frame, or an aim spot.
struct ObjectPoolTarget {
    PlacedObject* frameObject;      // the target
    AimSpot* aimSpot;               // or an aim spot
    Vec4 point;                     // the point, in the target's frame
    s32 aimMode;                    // ObjectPoolAimMode
    u8 aimModePadding[12];
    QuadraticCurve reachCurve;      // how far a shot is thrown over the distance to the target
    u8 reachCurvePadding[4];
    ValueRange reachRange;          // the reach's limits; 0 to 20000 at set-up
    u8 reachRangePadding[8];
    QuadraticCurve leadCurve;       // the time to aim ahead over the distance
    u8 leadCurvePadding[4];
    ValueRange leadTime;            // its limits
};

typedef char check_ObjectPoolTarget[sizeof(ObjectPoolTarget) == 0x70 ? 1 : -1];

// The heading a pool's shot is given in place of one toward the target.
struct ObjectPoolHeading {
    u32 flags;                      // ObjectPoolHeadingFlag bits
    f32 pitch;
    f32 yaw;
    f32 speed;
    TransformObject* frameObject;   // gives the yaw and the pitch
    PlacedObject* placedObject;     // gives the yaw
};

typedef char check_ObjectPoolHeading[sizeof(ObjectPoolHeading) == 0x18 ? 1 : -1];

struct ObjectPool : BaseObject {
    s32 entryCount;
    ObjectPoolEntry* entries;
    ObjectPoolShare* share; // null until it is asked for (GetObjectPoolShare)
    s32 holdsEntry;         // choose from the same entry each time instead of going on to the next one
    s32 entryIndex;         // the entry the last choice came from
    PlacedObject* chosenObject; // the object to launch next, or null
    s32 launchSourceId;     // the ids of the objects the records follow
    s32 targetId;
    s32 headingSourceId;
    s32 frameId;
    PlacedObject* launchFrame; // the moving frame the whole launch is in, and the shot stays in; or null
    ObjectPoolLaunch launch;
    ObjectPoolTarget target;
    ObjectPoolHeading heading;
    s32 idsResolved;        // the objects of the ids were looked up
};

typedef char check_ObjectPool[sizeof(ObjectPool) == 0x170 ? 1 : -1];

#endif
