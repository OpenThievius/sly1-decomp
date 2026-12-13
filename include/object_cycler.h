// SPDX-License-Identifier: CC0-1.0
// Class 0x40 (descriptor g_objectCyclerClass, 0x6A0 bytes), a part with collision that moves between
// states (the freeze method and the event handler set one, the update method steps it) and shows one
// of up to sixteen objects (or one of eight, in mode 1) at a time. Written for this project from
// what retail's code does (matching/config/us/classes.tsv; src/game/object_cycler.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset.
#ifndef OBJECT_CYCLER_H
#define OBJECT_CYCLER_H

#include "transform_object.h"
#include "collider.h"
struct PlayingSound;    // playing_sound.h

// Two floats the level data keeps as one doubleword (a range, a pair of times): InitObjectCycler
// sets them from tables of doublewords, UpdateObjectCycler and StartObjectCycler read each float.
struct __attribute__((packed)) PackedFloatPair {
    u64 v;
};
union FloatRange {
    PackedFloatPair pk;
    struct {
        f32 a;
        f32 b;
    };
};

// ObjectCycler::mode.
enum ObjectCyclerMode {
    OBJECT_CYCLER_MODE_LOOP = 0,  // flies with a looping sound, showing its objects in turn every frame
    OBJECT_CYCLER_MODE_PERCH = 1, // flaps its objects back and forth, lands on perches and sends messages
};

// ObjectCycler::state (SetObjectCyclerState).
enum ObjectCyclerState {
    OBJECT_CYCLER_STATE_NONE = -1,   // at set-up, and between two flights
    OBJECT_CYCLER_STATE_FLY = 0,     // flies a Hermite arc to a random point about its home
    OBJECT_CYCLER_STATE_STRUCK = 1,  // hit: falls, shrinks and drops its coins for 2 s
    OBJECT_CYCLER_STATE_GONE = 2,    // taken out of its parent after being struck
    OBJECT_CYCLER_STATE_APPEAR = 3,  // flies as in FLY while it grows to full size
    OBJECT_CYCLER_STATE_LAND = 5,    // flies to the landing point FindObjectCyclerLandingPoint found
    OBJECT_CYCLER_STATE_PERCH = 6,   // sits upright and still, showing its perched objects
};

// 0x40: mode 0 shows one object and keeps a handle at 0x5E4 (StartSoundEffect makes it), mode 1
// steps through its objects with the timers below.
struct ObjectCycler : Collider {
    s32 mode;               // 0x550: ObjectCyclerMode
    s32 state;              // 0x554: ObjectCyclerState, NONE at set-up
    f32 stateStart;         // 0x558: the time the state started
    f32 stateEnd;           // 0x55C: the time it ends
    s32 startState;         // 0x560: the state the start method starts in
    s32 count;              // 0x564: how many objects in objs
    s32 index;              // 0x568: the one shown
    PlacedObject* objs[16]; // 0x56C: found by kind 0x23C + i (LoadObjectCycler)
    s32 altCount;           // 0x5AC: how many in altObjects
    PlacedObject* altObjects[8]; // 0x5B0: mode 1 only: found by kind 0x24D + i
    PlacedObject* struckObject; // 0x5D0: link 0x256 (g_objectCyclerLoadLinks); drawn shrinking while the cycler is struck (DrawObjectCycler)
    MemberObject* group;    // 0x5D4: a 0x77 or 0x78 found by FindOrBuildMemberGroup (kept by the load method)
    PlacedObject* maskedObject; // 0x5D8: an object whose visibility mask it sets
    PackedFloatPair cyclerLink; // 0x5DC: its link in the world's list of cyclers (World::objectCyclers' link offset)
    PlayingSound* handle;   // 0x5E4: made by StartSoundEffect in mode 0, given back with StopSoundRecord
    u8 pad5E8[0x5F0 - 0x5E8];
    Vec4 targetPos;         // 0x5F0: where states 0, 3 and 5 send it: the end of its Hermite move (SetObjectCyclerState)
    Vec4 targetVelocity;    // 0x600: and its velocity there (SetObjectCyclerState)
    FloatRange targetRadiusRange; // 0x610: g_cyclerTargetRadiusRange at set-up: the radius of targetPos about initialPos
    FloatRange targetHeightRange; // 0x618: g_cyclerTargetHeightRange: its height
    FloatRange tangentRadiusRange; // 0x620: g_cyclerTangentRadiusRange: the radius of targetVelocity
    FloatRange tangentHeightRange; // 0x628: g_cyclerTangentHeightRange: its height
    s32 swapKind;           // 0x630: the kind (or -1) whose object the shown one is swapped for near the end of a state (mode 1)
    s32 swapIndex;          // 0x634: the index of that object in objs
    f32 swapTail;           // 0x638: the last fraction of a state in which the swapped object is shown
    FloatRange checkDelay;  // 0x63C: g_cyclerCheckDelayRange; the range RandomFloatInRange picks the delay between checks from
    f32 stepInterval;       // 0x644: seconds between steps of the index (mode 1)
    f32 nextStepTime;       // 0x648: the clock value at which the index steps next
    f32 searchRadius;       // 0x64C: twice sphereRadius
    FloatRange holdExtraRange; // 0x650: g_cyclerHoldExtraRange: added to stateEnd on entering state 6
    FloatRange advanceDelayRange; // 0x658: g_cyclerAdvanceDelayRange: the delay to the next advance in state 6
    FloatRange wrapDelayRange; // 0x660: g_cyclerWrapDelayRange: the same when the index wrapped to 0
    f32 nextAdvanceTime;    // 0x668: state 6: the clock value at which the index advances next
    f32 lastLookTime;       // 0x66C: the clock when IsObjectCyclerUnsupported last looked
    FloatRange messageIntervalRange; // 0x670: g_cyclerMessageIntervalRange: the interval to the next message
    BaseObject* messageReceiver; // 0x678: told (message 6) when the clock passes nextMessageTime
    BaseObject* messageSource; // 0x67C: whose point the message gives, when set
    f32 nextMessageTime;    // 0x680: the clock when messageReceiver is told next
    f32 triggerDistance;    // 0x684: a distance (IsActiveColliderNearObjectCycler compares the active collider's point with it)
    f32 nextCheckTime;      // 0x688: mode 1: the clock value of the next FindObjectCyclerLandingPoint check
    s32 indexStep;          // 0x68C: 1 at set-up, then 1 or -1: how far each step moves the index
    s32 coinDropCount;      // 0x690: the coins it drops (CoinDropCount), COIN_DROP_ASSISTED at set-up
    s32 coinDropKeepsCountdowns; // 0x694: set, its drop does not advance the assist controller's countdowns
    u8 pad698[0x6A0 - 0x698];
};

typedef char check_ObjectCycler[sizeof(ObjectCycler) == 0x6A0 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
// (The event handler, HandleObjectCyclerObjectEvent, takes a message record only that file knows.)
void InitObjectCycler(ObjectCycler* self);                       // class 0x40's init method
void CopyObjectCycler(ObjectCycler* self, ObjectCycler* src);    // class 0x40's copy method
void LoadObjectCycler(ObjectCycler* self, void* stream);         // class 0x40's load method
void StartObjectCycler(ObjectCycler* self);                      // class 0x40's start method
void UpdateObjectCycler(ObjectCycler* self, f32 dt);             // class 0x40's update method
void SetObjectCyclerHandle(ObjectCycler* self, s32 stop);        // class 0x40's freeze method
void DrawObjectCycler(ObjectCycler* self, void* camera, void* quads); // class 0x40's draw method

#endif
