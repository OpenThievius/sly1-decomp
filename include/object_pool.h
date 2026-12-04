// SPDX-License-Identifier: CC0-1.0
// Class 0x8C, the object pool (descriptor D_0021E2B8, 0x170 bytes), a direct child of the root class 0x01, and
// no class under it. Written for this project from what retail's code does
// (config/us/classes.tsv). Its own methods are func_001A7FE8 (slot 0), func_001A80E0 (7),
// func_001A84C8 (9), func_001A8590 (16) and func_001A86F8 (20); the functions
// func_001B4AA0..func_001B4B48 that the table lists after slot 27 take other objects (records
// and nodes of other classes) and are not this class's.
//
// Fields follow the root's and end at the descriptor's size; pads keep each at its retail offset.
#ifndef OBJECT_POOL_H
#define OBJECT_POOL_H

#include "base_object.h"
#include "shapes.h"   // Quad16

struct Quad16;

// How an object pool aims its shot at the target (ObjectPool::aimMode, also the mode of the
// target record ComputeObjectPoolTargetPoint reads). Only level data and scripts set it.
enum ObjectPoolAimMode {
    OBJECT_POOL_AIM_MODE_CURRENT = 0,   // at the target point as it is now
    OBJECT_POOL_AIM_MODE_LEAD = 1,      // where the target's frame will be after a lead time
    OBJECT_POOL_AIM_MODE_HOMING = 2,    // as LEAD, and the shot (class 0x3E) is handed the target's frame to follow
};

// ObjectPool::heading's flags: which parts of the launch heading the record gives.
enum ObjectPoolHeadingFlag {
    OBJECT_POOL_HEADING_FLAG_PITCH = 0x1,   // the pitch, from the record or its objects
    OBJECT_POOL_HEADING_FLAG_YAW = 0x2,     // the yaw
    OBJECT_POOL_HEADING_FLAG_SPEED = 0x4,   // the record's speed in place of the shot's own
};

// 0x3C: a record a pool shares with the pools copied from it (GetObjectPoolShare, CopyObjectPool).
struct ObjectPoolShare {
    s32 owner;              // 0x0: the pool
    s32 shared;             // 0x04: nonzero on a copy that shares its original's objects
    s32 role;               // 0x08: 0 none, 1 the original (sharers lists the copies), 2 a copy (sharers is the original)
    union {
        s32 fC;             // 0xC
        Quad16* savedPoses; // 0x0C: two quadwords per entry, allocated by func_001A8208
    };
    s32 chosenPose;         // 0x10: the saved poses of the chosen object
    void* sharers;          // 0x14: the copies, or the original
};

// 0x110: the reach (the distance a shot is aimed at) as a quadratic of the distance to the
// target; InitObjectPool resets it to (0, 1.0f, 0), the distance itself.
struct V8C {
    s32 a;
    f32 b;
    s32 c;
};

// One entry of an object pool: an object found by id and the copies of it func_001A8208 makes.
struct ObjectPoolEntry {
    s32 id;                 // 0x00: the id of the object (func_001A8150, func_001A8208)
    s32 count;              // 0x04: the objects in use; func_001A87E0 caps it at total
    void** objects;         // 0x08: the object and its copies
    s32 total;              // 0x0C: the objects func_001A8208 made
    s32 flags;              // 0x10: 1 keeps a chosen object in the list (func_001A8AF8), 2 enables the entry
};

typedef char check_ObjectPoolEntry[sizeof(ObjectPoolEntry) == 0x14 ? 1 : -1];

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
    s32 chosenObject;       // 0x48: the object chosen (func_001A8AF8); func_001A8C50 tests it, func_001A93C8 clears it
    s32 launchSourceId;     // 0x4C: object ids from level data, -1 for none (InitObjectPool):
    s32 targetId;           // 0x50  StartObjectPool files each found object into its record
    s32 headingSourceId;    // 0x54
    s32 frameId;            // 0x58
    void* launchFrame;      // 0x5C: the frame the whole launch is in, and the shot's
    void* launchPointObject;  // 0x60: the launch record (ObjectPoolLaunch): a point object,
    void* launchFrameObject;  // 0x64: an object whose frame it takes,
    void* launchPlacedObject; // 0x68: or a placed object whose frame and motion it takes
    u8 pad6C[0xD8 - 0x6C];
    f32 lifetime;           // 0xD8: the time a shot of class 0x3B lives (5 s by default)
    u8 padDC[0xE0 - 0xDC];
    void* targetFrameObject;  // 0xE0: the target record (ObjectPoolTarget): the target's frame,
    void* targetPointObject;  // 0xE4: or a point object of class 0x75 (its frame and local point)
    u8 padE8[0xF0 - 0xE8];
    union {
        Quad16 targetPoint; // 0xF0: the target point, in the frame; func_0018B340 copies it in whole
        f32 targetPointXyz[4]; // (its z, 0xF8, set or raised after the copy)
    };
    s32 aimMode;            // 0x100: ObjectPoolAimMode
    u8 pad104[0x110 - 0x104];
    V8C reachPolynomial;    // 0x110
    u8 pad11C[0x120 - 0x11C];
    s32 reachMin;           // 0x120: the reach's clamp
    f32 reachMax;           // 0x124
    u8 pad128[0x144 - 0x128];
    f32 leadTimeMax;        // 0x144: the lead time's upper clamp (the largest float by default)
    u8 pad148[0x150 - 0x148];
    u8 heading[0x10];       // 0x150: the heading record (ObjectPoolHeadingFlag flags, pitch, yaw, speed), cleared with the 8 bytes after it
    void* headingObject;    // 0x160: the object whose yaw and pitch it takes,
    void* headingCollider;  // 0x164: or the collider's
    s32 idsResolved;        // 0x168: set once the ids are looked up
    u8 pad16C[0x170 - 0x16C];
};

typedef char check_ObjectPool[sizeof(ObjectPool) == 0x170 ? 1 : -1];

void InitObjectPool(ObjectPool* self);                  // slot 0
void UnregisterObjectPool(ObjectPool* self);                  // slot 7
void CopyObjectPool(ObjectPool* self, ObjectPool* other);      // slot 9
void StartObjectPool(ObjectPool* self);                  // slot 16
void ClearObjectPoolChoiceIfFlag(ObjectPool* self, s32 flag);        // slot 20

#endif
