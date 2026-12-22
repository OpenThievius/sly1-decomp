// SPDX-License-Identifier: CC0-1.0
// Bee (descriptor g_beeClass, 0x6A0 bytes), a bee: the levels of both versions place it only in A
// Stealthy Approach, whose bees break for coins, and in The Eye of the Storm, one of them under
// Raleigh's boss object (RaleighBoss), whose bees he swallows (the levels' object lists, on US and
// in each of PAL's five languages). It is a collider that flies Hermite arcs about its home (to
// random points about 200 out and 100 up), banking into its turns, and shows one of its objects at
// a time. In mode 0 it flies without stopping, with a looping sound, showing its up to sixteen
// flying objects in turn every frame. In mode 1, which no level uses, it steps its flying objects
// back and forth, every 15 to 60 s seeks the nearest perch curve and lands on it, then sits 30 to
// 120 s stepping through its eight perched objects, and takes off (upward at 400) when nothing is
// under it or the player's position half a second ahead comes within triggerDistance; flying, it
// asks an effect spawner to emit behind it every 5 to 15 s. Any object event strikes it: it drops
// coins, plays the sound the rat makes when caught, sends its member group a spawn message, falls
// and fades out, and leaves after 2 s.
//
// Its fields follow Collider's and end at the size the descriptor gives; the pads keep every
// field at its offset.
#ifndef BEE_H
#define BEE_H

#include "transform_object.h"
#include "collider.h"
#include "value_range.h"
struct BufferedStream;  // buffered_stream.h
struct Camera;          // camera.h
struct PlayingSound;    // playing_sound.h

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

// How many objects it shows: up to 16 flying ones and, in perch mode, 8 perched ones.
#define BEE_FLY_OBJECT_COUNT 16
#define BEE_PERCH_OBJECT_COUNT 8

// 0x40: mode 0 shows its objects in turn, one a frame, and keeps a handle on its looping sound at
// 0x5E4 (StartSoundEffect makes it); mode 1 steps through its objects with the timers below.
struct Bee : Collider {
    s32 mode;               // BeeMode; set only at load (a property record, class default 0): its property has no setter, so no script can write it, and no level sets it to 1
    s32 state;              // BeeState, NONE at set-up
    f32 stateStart;         // the time the state started
    f32 stateEnd;           // the time it ends
    s32 startState;         // the state the start method starts in
    s32 count;              // how many objects in objs
    s32 index;              // the one shown
    PlacedObject* objs[BEE_FLY_OBJECT_COUNT]; // found by kind 0x23C + i (LoadBee)
    s32 altCount;           // how many in altObjects
    PlacedObject* altObjects[BEE_PERCH_OBJECT_COUNT]; // mode 1 only: found by kind 0x24D + i
    PlacedObject* struckObject; // link 0x256 (g_beeLoadLinks); drawn fading out while the bee is struck (DrawBee)
    TriggeredEffect* group;    // a 0x77 or 0x78 found by FindOrGroupTriggeredEffects (kept by the load method)
    PlacedObject* maskedObject; // an object whose visibility mask it sets
    ListLink beeLink; // its link in the world's list of bees (World::bees' link offset), which only mode 0 stays in and nothing reads
    PlayingSound* handle;   // made by StartSoundEffect in mode 0, given back with StopSoundRecord
    Vec4 targetPos;         // where states 0, 3 and 5 send it: the end of its Hermite move (SetBeeState)
    Vec4 targetVelocity;    // and its velocity there (SetBeeState)
    ValueRange targetRadiusRange; // g_beeTargetRadiusRange at set-up: the radius of targetPos about initialPos
    ValueRange targetHeightRange; // g_beeTargetHeightRange: its height
    ValueRange tangentRadiusRange; // g_beeTangentRadiusRange: the radius of targetVelocity
    ValueRange tangentHeightRange; // g_beeTangentHeightRange: its height
    s32 swapKind;           // the kind (or -1) whose object the shown one is swapped for near the end of a state (mode 1)
    s32 swapIndex;          // the index of that object in objs
    f32 swapTail;           // the last fraction of a state in which the swapped object is shown
    ValueRange checkDelay;  // g_beeCheckDelayRange; the range RandomFloatInRange picks the delay between checks from
    f32 stepInterval;       // seconds between steps of the index (mode 1)
    f32 nextStepTime;       // the clock value at which the index steps next
    f32 searchRadius;       // twice sphereRadius
    ValueRange holdExtraRange; // g_beeHoldExtraRange: added to stateEnd on entering state 6
    ValueRange advanceDelayRange; // g_beeAdvanceDelayRange: the delay to the next advance in state 6
    ValueRange wrapDelayRange; // g_beeWrapDelayRange: the same when the index wrapped to 0
    f32 nextAdvanceTime;    // state 6: the clock value at which the index advances next
    f32 lastLookTime;       // the clock when IsBeeUnsupported last looked
    ValueRange messageIntervalRange; // g_beeMessageIntervalRange (5 to 15 s): the interval to the next spawn message
    BaseObject* messageReceiver; // link 0x259: the effect spawner sent a spawn message (point and direction) when the clock passes nextMessageTime
    BaseObject* messageSource; // link 0x25A: whose world position the message gives as its point, when set
    f32 nextMessageTime;    // the clock when messageReceiver is sent the next message
    f32 triggerDistance;    // perched, it takes off when the active collider's position half a second ahead is nearer (IsActiveColliderNearBee)
    f32 nextCheckTime;      // mode 1: the clock value of the next FindBeeLandingPoint check
    s32 indexStep;          // 1 at set-up, then 1 or -1: how far each step moves the index
    s32 coinDropCount;      // the coins it drops (CoinDropCount), COIN_DROP_ASSISTED at set-up
    s32 coinDropKeepsCountdowns; // set, its drop does not advance the assist controller's countdowns
};

typedef char check_Bee[sizeof(Bee) == 0x6A0 ? 1 : -1];

#endif
