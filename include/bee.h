// SPDX-License-Identifier: CC0-1.0
// The bee (Bee): the bees of A Stealthy Approach, which break for coins, and the ones Raleigh swallows
// in The Eye of the Storm. It flies about its home on Hermite arcs, banking into its turns, and is
// drawn as a flipbook, one of its frames at a time. Any hit strikes it: it drops coins, falls and
// fades out.
//
// Its other mode, which no level uses, now and then lands on a perch curve and sits there until Sly
// comes near, and emits an effect behind it as it flies.
#ifndef BEE_H
#define BEE_H

#include "transform_object.h"
#include "collider.h"
#include "value_range.h"

struct BufferedStream;  // buffered_stream.h
struct Camera;          // camera.h
struct PlayingSound;    // playing_sound.h
struct AimSpot;         // aim_spot.h
struct TriggeredEffect; // triggered_effect.h

// Bee::mode.
enum BeeMode {
    BEE_MODE_BUZZ = 0,  // flies without a stop, buzzing, a new frame each update
    BEE_MODE_PERCH = 1, // runs its frames back and forth, lands on perch curves
};

// Bee::state (SetBeeState).
enum BeeState {
    BEE_STATE_NONE = -1,   // before the first state, and between two flights
    BEE_STATE_FLY = 0,     // to a random point about its home
    BEE_STATE_STRUCK = 1,  // hit: falls and fades out
    BEE_STATE_GONE = 2,    // out of the world after being struck
    BEE_STATE_APPEAR = 3,  // flies as in FLY while it fades in
    BEE_STATE_HELD = 4,    // does not move by itself (the bees Raleigh swallows)
    BEE_STATE_LAND = 5,    // to the landing point it found
    BEE_STATE_PERCH = 6,   // sits upright and still
};

// The most frames it holds, flying and perched.
#define BEE_FLY_FRAME_CAPACITY 16
#define BEE_PERCH_FRAME_CAPACITY 8

struct Bee : Collider {
    s32 mode;               // BeeMode, a level property
    s32 state;              // BeeState
    f32 stateStart;         // the time the state started
    f32 stateEnd;           // the time it ends
    s32 startState;         // the BeeState it starts in, a level property
    s32 flyFrameCount;
    s32 frame;              // the frame shown, of flyFrames or perched of perchFrames
    PlacedObject* flyFrames[BEE_FLY_FRAME_CAPACITY];
    s32 perchFrameCount;
    PlacedObject* perchFrames[BEE_PERCH_FRAME_CAPACITY];
    PlacedObject* struckObject; // what it shows, fading out, while struck
    TriggeredEffect* hitEffect; // the effects played when it is struck
    AimSpot* aimSpot;       // where Sly's attacks aim at it
    ListLink beeLink;       // its link in World::bees
    PlayingSound* loopSound; // its buzz
    Vec4 targetPos;         // where its flight ends
    Vec4 targetVelocity;    // and its velocity there
    ValueRange targetRadiusRange; // how far to the side of its home it picks targetPos
    ValueRange targetHeightRange; // and how far above it
    ValueRange targetSpeedRange; // the horizontal speed of targetVelocity
    ValueRange targetClimbSpeedRange; // and the vertical one
    s32 endFrameId;         // the id of the frame it ends a flight with, -1 for none (perch mode)
    s32 endFrame;           // that frame's index in flyFrames
    f32 endFrameShare;      // the last fraction of the flight that shows it
    ValueRange landingCheckDelayRange; // the seconds between looks for a place to land
    f32 flyFrameInterval;   // the seconds a frame shows, flying in perch mode
    f32 nextFlyFrameTime;
    f32 searchRadius;       // how near its landing point it lands, and how far below it looks for support
    ValueRange perchTimeRange; // how long it stays perched
    ValueRange perchFrameDelayRange; // the seconds a perched frame shows
    ValueRange perchRestDelayRange; // the same for the first of them
    f32 nextPerchFrameTime;
    f32 lastSupportCheckTime; // when IsBeeUnsupported last looked
    ValueRange spawnIntervalRange; // the seconds between effects behind it
    BaseObject* spawner;    // the effect spawner that makes them
    BaseObject* spawnPoint; // where; null, at the bee
    f32 nextSpawnTime;
    f32 scareDistance;      // perched, it flies off when Sly will be nearer than this
    f32 nextLandingCheckTime;
    s32 frameStep;          // 1 or -1: which way flyFrames runs in perch mode
    s32 coinDropCount;      // the coins it drops (CoinDropCount)
    s32 coinDropSkipsAssist; // set, its drop does not count toward the next bonus or life
};

typedef char check_Bee[sizeof(Bee) == 0x6A0 ? 1 : -1];

#endif
