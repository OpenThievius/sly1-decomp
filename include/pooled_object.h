// SPDX-License-Identifier: CC0-1.0
// Class 0x46 (descriptor g_pooledObjectClass, 0x590 bytes): a collision object with a state of its own
// (SetPooledObjectState sets it; slot 17, UpdatePooledObject, runs it), kept in the world's list at +0x1C78.
// Written for this project from what retail's code does (matching/config/us/classes.tsv).
#ifndef POOLED_OBJECT_H
#define POOLED_OBJECT_H

#include "collider.h"
#include "class_id.h"

struct PooledHolder;    // masked_collider.h
struct MemberObject;    // transform_object.h
struct AnimationPlayer; // attachment.h
struct BufferedStream;

// Eight bytes at an odd word offset, which slot 9 keeps across the copy (CopyPooledObject).
struct __attribute__((packed)) PooledKeptPair {
    u64 value;
};

// A pooled object's states (PooledObject::state; SetPooledObjectState).
enum PooledObjectState {
    POOLED_STATE_NONE = -1,     // just set up
    POOLED_STATE_FREE = 0,      // in the world's queue of free objects (AddToWorldQueue)
    POOLED_STATE_HELD = 1,      // taken by a holder, waiting at its saved pose to be thrown (AcquirePooledObject)
    POOLED_STATE_THROWN = 2,    // in flight toward its target (UpdateThrownPooledObject)
    POOLED_STATE_SETTLING = 3,  // caught, playing its landing clip
    POOLED_STATE_LANDED = 4,    // caught; fades once its delay is over and Sly does not hold its catcher
    POOLED_STATE_FADING = 5,    // fading out, to go back to the free queue
};

struct PooledObject : Collider {
    s32 state;              // 0x550: SetPooledObjectState (-1 at set-up, 0 on entering the world)
    f32 stateTime;          // 0x554: the clock when the state changed (g_gameTime)
    f32 flightSpeed;        // 0x558: thrown, the speed it flies at toward flightTarget (UpdateThrownPooledObject)
    f32 throwEventValue;    // 0x55C: handed to SendPointEventToWorldListener when it is thrown (ThrowHeldPooledObject)
    f32 landEventValue;     // 0x560: handed to SendPointEventToWorldListener when it lands (UpdateThrownPooledObject)
    f32 fadeOutTime;        // 0x564: handed to FadeOutPlacedObject when the state becomes 5
    f32 delay;              // 0x568: slot 17 waits this long in state 4
    PooledKeptPair ownWords; // 0x56C: the object's own, kept across a copy (CopyPooledObject)
    Animation* landingClip; // 0x574: the clip it plays as it comes to rest on a catcher (UpdateThrownPooledObject)
    AnimationPlayer* landingPlayer; // 0x578: the player of its landing clip, whose end (notification 6) clears it (slot 13)
    Collider* flightTarget; // 0x57C: thrown (state 2), the object it flies at (UpdateThrownPooledObject); cleared when the state leaves 2
    f32 flightTime;         // 0x580: thrown, the time it takes to reach its target at flightSpeed (ThrowHeldPooledObject)
    f32 aimHeight;          // 0x584: thrown, the height above flightTarget it aims at (UpdateThrownPooledObject)
    PooledHolder* taker;  // 0x588: the class 0x23 object that took it (AcquirePooledObject; TestPooledHolderIgnoresContact)
    MemberObject* memberGroup; // 0x58C: the member (class 0x77) or member group (0x78) FindOrBuildMemberGroup finds (slot 10); told where it landed (UpdateThrownPooledObject)
};

typedef char check_PooledObject[sizeof(PooledObject) == 0x590 ? 1 : -1];

void InitPooledObject(PooledObject* self);                              // slot 0
void AddToWorldQueue(PooledObject* self);                               // slot 3
void RemoveFromWorldQueue(PooledObject* self);                          // slot 6
void CopyPooledObject(PooledObject* self, Collider* other);             // slot 9
void LoadPooledObject(PooledObject* self, BufferedStream* stream);      // slot 10
void HandlePooledObjectNotification(PooledObject* self, s32 kind, void* msg); // slot 13
void StartPooledObject(PooledObject* self);                             // slot 16
void UpdatePooledObject(PooledObject* self, f32 dt);                    // slot 17
void SetPooledObjectState(PooledObject* self, s32 state);               // sets the state

#endif
