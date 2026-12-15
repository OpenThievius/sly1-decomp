// SPDX-License-Identifier: CC0-1.0
// Class 0x40 (descriptor g_beeClass, 0x6A0 bytes), a bee: the levels of both versions place it
// only in A Stealthy Approach, whose bees break for coins, and in The Eye of the Storm, one of them
// under Raleigh's boss object (class 0x0B), whose bees he swallows (the levels' object lists, on
// US and in each of PAL's five languages). It is a collider that flies Hermite arcs about its home
// (to random points about 200 out and 100 up), banking into its turns, and shows one of its
// objects at a time. In mode 0 it flies without stopping, with a looping sound, showing its up to
// sixteen flying objects in turn every frame. In mode 1, which no level uses, it steps its flying
// objects back and forth, every 15 to 60 s seeks the nearest perch curve (class 0x72) and lands on
// it, then sits 30 to 120 s stepping through its eight perched objects, and takes off (upward at
// 400) when nothing is under it or the player's position half a second ahead comes within
// triggerDistance; flying, it asks an effect spawner to emit behind it every 5 to 15 s. Any object
// event strikes it: it drops coins, plays the sound the rat makes when caught, sends its member
// group a spawn message, falls and fades out, and leaves after 2 s. Written for this project from
// what the game's code does (src/game/bee.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its offset.
#ifndef BEE_H
#define BEE_H

#include "transform_object.h"
#include "collider.h"
struct BufferedStream;  // buffered_stream.h
struct Camera;          // camera.h
struct PlayingSound;    // playing_sound.h

// Two floats the level data keeps as one doubleword (a range, a pair of times): InitBee
// sets them from tables of doublewords, UpdateBee and StartBee read each float.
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

// Bee::mode.
enum BeeMode {
    BEE_MODE_LOOP = 0,  // flies with a looping sound, showing its objects in turn every frame
    BEE_MODE_PERCH = 1, // steps its objects back and forth, lands on perch curves and has its spawner emit behind it
};

// Bee::state (SetBeeState).
enum BeeState {
    BEE_STATE_NONE = -1,   // at set-up, and between two flights
    BEE_STATE_FLY = 0,     // flies a Hermite arc to a random point about its home
    BEE_STATE_STRUCK = 1,  // hit: falls, fades out and drops its coins for 2 s
    BEE_STATE_GONE = 2,    // taken out of its parent after being struck
    BEE_STATE_APPEAR = 3,  // flies as in FLY while it fades in
    BEE_STATE_LAND = 5,    // flies to the landing point FindBeeLandingPoint found
    BEE_STATE_PERCH = 6,   // sits upright and still, showing its perched objects
};

// 0x40: mode 0 shows its objects in turn, one a frame, and keeps a handle on its looping sound at
// 0x5E4 (StartSoundEffect makes it); mode 1 steps through its objects with the timers below.
struct Bee : Collider {
    s32 mode;               // 0x550: BeeMode; set only at load (a property record, class default 0): its property has no setter, so no script can write it, and no level sets it to 1
    s32 state;              // 0x554: BeeState, NONE at set-up
    f32 stateStart;         // 0x558: the time the state started
    f32 stateEnd;           // 0x55C: the time it ends
    s32 startState;         // 0x560: the state the start method starts in
    s32 count;              // 0x564: how many objects in objs
    s32 index;              // 0x568: the one shown
    PlacedObject* objs[16]; // 0x56C: found by kind 0x23C + i (LoadBee)
    s32 altCount;           // 0x5AC: how many in altObjects
    PlacedObject* altObjects[8]; // 0x5B0: mode 1 only: found by kind 0x24D + i
    PlacedObject* struckObject; // 0x5D0: link 0x256 (g_beeLoadLinks); drawn fading out while the bee is struck (DrawBee)
    MemberObject* group;    // 0x5D4: a 0x77 or 0x78 found by FindOrBuildMemberGroup (kept by the load method)
    PlacedObject* maskedObject; // 0x5D8: an object whose visibility mask it sets
    PackedFloatPair beeLink; // 0x5DC: its link in the world's list of bees (World::bees' link offset), which only mode 0 stays in and nothing reads
    PlayingSound* handle;   // 0x5E4: made by StartSoundEffect in mode 0, given back with StopSoundRecord
    u8 pad5E8[0x5F0 - 0x5E8];
    Vec4 targetPos;         // 0x5F0: where states 0, 3 and 5 send it: the end of its Hermite move (SetBeeState)
    Vec4 targetVelocity;    // 0x600: and its velocity there (SetBeeState)
    FloatRange targetRadiusRange; // 0x610: g_beeTargetRadiusRange at set-up: the radius of targetPos about initialPos
    FloatRange targetHeightRange; // 0x618: g_beeTargetHeightRange: its height
    FloatRange tangentRadiusRange; // 0x620: g_beeTangentRadiusRange: the radius of targetVelocity
    FloatRange tangentHeightRange; // 0x628: g_beeTangentHeightRange: its height
    s32 swapKind;           // 0x630: the kind (or -1) whose object the shown one is swapped for near the end of a state (mode 1)
    s32 swapIndex;          // 0x634: the index of that object in objs
    f32 swapTail;           // 0x638: the last fraction of a state in which the swapped object is shown
    FloatRange checkDelay;  // 0x63C: g_beeCheckDelayRange; the range RandomFloatInRange picks the delay between checks from
    f32 stepInterval;       // 0x644: seconds between steps of the index (mode 1)
    f32 nextStepTime;       // 0x648: the clock value at which the index steps next
    f32 searchRadius;       // 0x64C: twice sphereRadius
    FloatRange holdExtraRange; // 0x650: g_beeHoldExtraRange: added to stateEnd on entering state 6
    FloatRange advanceDelayRange; // 0x658: g_beeAdvanceDelayRange: the delay to the next advance in state 6
    FloatRange wrapDelayRange; // 0x660: g_beeWrapDelayRange: the same when the index wrapped to 0
    f32 nextAdvanceTime;    // 0x668: state 6: the clock value at which the index advances next
    f32 lastLookTime;       // 0x66C: the clock when IsBeeUnsupported last looked
    FloatRange messageIntervalRange; // 0x670: g_beeMessageIntervalRange (5 to 15 s): the interval to the next spawn message
    BaseObject* messageReceiver; // 0x678: link 0x259: the effect spawner sent a spawn message (point and direction) when the clock passes nextMessageTime
    BaseObject* messageSource; // 0x67C: link 0x25A: whose world position the message gives as its point, when set
    f32 nextMessageTime;    // 0x680: the clock when messageReceiver is sent the next message
    f32 triggerDistance;    // 0x684: perched, it takes off when the active collider's position half a second ahead is nearer (IsActiveColliderNearBee)
    f32 nextCheckTime;      // 0x688: mode 1: the clock value of the next FindBeeLandingPoint check
    s32 indexStep;          // 0x68C: 1 at set-up, then 1 or -1: how far each step moves the index
    s32 coinDropCount;      // 0x690: the coins it drops (CoinDropCount), COIN_DROP_ASSISTED at set-up
    s32 coinDropKeepsCountdowns; // 0x694: set, its drop does not advance the assist controller's countdowns
    u8 pad698[0x6A0 - 0x698];
};

typedef char check_Bee[sizeof(Bee) == 0x6A0 ? 1 : -1];

// The methods; a slot's function takes its class's object.
// (The event handler, HandleBeeObjectEvent, takes a message record only that file knows.)
void InitBee(Bee* self);                       // class 0x40's init method
void CopyBee(Bee* self, Bee* src);    // class 0x40's copy method
void LoadBee(Bee* self, BufferedStream* stream); // class 0x40's load method
void StartBee(Bee* self);                      // class 0x40's start method
void UpdateBee(Bee* self, f32 dt);             // class 0x40's update method
void SetBeeHandle(Bee* self, s32 stop);        // class 0x40's freeze method
void DrawBee(Bee* self, Camera* camera, void* quads); // class 0x40's draw method

#endif
