// SPDX-License-Identifier: CC0-1.0
// Class 0x46 (descriptor g_pooledObjectClass, 0x590 bytes): a collision object with a state of its own
// (SetPooledObjectState sets it; slot 17, UpdatePooledObject, runs it), kept in the world's list at +0x1C78.
// Written for this project from what retail's code does (config/us/classes.tsv).
#ifndef POOLED_OBJECT_H
#define POOLED_OBJECT_H

#include "collider.h"
struct BufferedStream;

// Eight bytes at an odd word offset, which slot 9 keeps across the copy (CopyPooledObject).
struct __attribute__((packed)) PooledKeptPair {
    u64 value;
};

struct PooledObject : Collider {
    s32 state;              // 0x550: SetPooledObjectState (-1 at set-up, 0 on entering the world)
    f32 stateTime;          // 0x554: the clock when the state changed (g_gameTime)
    union {
        PooledObject* next;          // 0x558: the next in the list at g_partList (SelectEarliestPooledObject)
        f32 holdSpeed;               // 0x558: held, the speed it follows its holder at (UpdateHeldPooledObject)
    };
    f32 throwEventValue;    // 0x55C: handed to SendPointEventToWorldListener when it is thrown (ThrowHeldPooledObject)
    f32 landEventValue;     // 0x560: handed to SendPointEventToWorldListener when it lands (UpdateHeldPooledObject)
    f32 fadeOutTime;        // 0x564: handed to FadeOutPlacedObject when the state becomes 5
    f32 delay;              // 0x568: slot 17 waits this long in state 4
    PooledKeptPair keep56C;         // 0x56C: kept by slot 9
    void* watchedAnimation; // 0x574: not read here
    void* watched;        // 0x578: the object whose message (kind 6) clears it (slot 13)
    union {
        s32 holderBits;     // 0x57C: the same, cleared as an integer when the state leaves 2
        Collider* holder;   // 0x57C: in state 2, the object it follows (UpdateHeldPooledObject)
    };
    union {
        s32 flightTimeBits; // 0x580: the same, cleared as an integer when the state leaves 2
        f32 flightTime;     // 0x580: thrown, the time it takes to reach its holder at holdSpeed (ThrowHeldPooledObject)
    };
    union {
        s32 holdHeightBits; // 0x584: the same, cleared as an integer when the state leaves 2
        f32 holdHeight;     // 0x584: in state 2, its height above the holder (UpdateHeldPooledObject)
    };
    void* taker;          // 0x588: the class 0x23 object that took it (AcquirePooledObject; TestPooledHolderMayContact)
    void* memberGroup;        // 0x58C: the group or member FindOrBuildMemberGroup finds (slot 10)
};

typedef char check_PooledObject[sizeof(PooledObject) == 0x590 ? 1 : -1];

void InitPooledObject(PooledObject* self);                          // slot 0
void AddToWorldQueue(PooledObject* self);                          // slot 3
void RemoveFromWorldQueue(PooledObject* self);                          // slot 6
void CopyPooledObject(PooledObject* self, Collider* other);              // slot 9
void LoadPooledObject(PooledObject* self, BufferedStream* stream);                          // slot 10
void HandlePooledObjectNotification(PooledObject* self, s32 kind, void* msg);     // slot 13
void StartPooledObject(PooledObject* self);                          // slot 16
void UpdatePooledObject(PooledObject* self, f32 dt);                  // slot 17
void SetPooledObjectState(PooledObject* self, s32 state);               // sets the state

#endif
