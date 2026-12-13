// SPDX-License-Identifier: CC0-1.0
// Class 0x41 (descriptor g_ratClass, 0x670 bytes), a rat: a small body that
// idles and wanders about its home, and when the active collider comes within 300 (half a second
// ahead) runs off with its neighbors to a rat hole (class 0x7C, the world's ratHoles),
// hides inside it for 3 to 15 seconds and comes out once the collider is 600 away. It hops when
// stuck. Hit, it plays its catch sound, drops coins (DropRewardPickups) and leaves. It draws
// itself as a flipbook: an idle object, then a cycle of frames (ids 0x269 to 0x278 wandering,
// 0x279 to 0x287 fleeing) that steps each time it has moved a set distance. [inference: the
// game's rats, from this behavior alone; retail names none] Written for this project from
// what retail's code does (matching/config/us/classes.tsv; src/game/object_gatherer.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset.
#ifndef RAT_H
#define RAT_H

#include "collider.h"

struct RatHole;         // class 0x7C (transform_object.h)
struct MemberObject;    // class 0x77 (transform_object.h)

// A list link (next and previous) as CopyRat (the rat's copy method) keeps it across the copy, read
// as one unaligned doubleword.
struct __attribute__((packed)) PackedS64 {
    s64 v;
};

// Rat::state (SetRatState, UpdateRat).
enum RatState {
    RAT_STATE_NONE = -1,   // before the first state is set (StartRat)
    RAT_STATE_IDLE = 0,    // stands still for idleTimeMin..idleTimeMax seconds
    RAT_STATE_WANDER = 1,  // runs to a random point within wanderRadius of initialPos
    RAT_STATE_FLEE = 2,    // runs to the rat hole chosen away from the active collider
    RAT_STATE_CAUGHT = 3,  // hit: drops its coins and leaves the world
    RAT_STATE_HIDDEN = 4,  // inside the rat hole: suspended, not drawn
};

struct Rat : Collider {
    s32 state;              // 0x550: RatState; RAT_STATE_NONE at set-up (StartRat, the rat's start method)
    f32 stateStartTime;     // 0x554: the clock when the state last changed (SetRatState)
    f32 stateEndTime;       // 0x558: when the state next changes
    f32 nextSoundTime;      // 0x55C: the clock of its next idle sound (about 3 seconds apart, NextRatSoundTime)
    s32 frame;              // 0x560: the frame of the cycle it shows (ApplyRatTransform)
    s32 wanderFrameCount;   // 0x564: how many of wanderFrames are filled (LoadRat, the rat's load method)
    PlacedObject* wanderFrames[16]; // 0x568: the wandering cycle, its children of ids 0x269..0x278
    s32 fleeFrameCount;     // 0x5A8: how many of fleeFrames are filled
    PlacedObject* fleeFrames[16]; // 0x5AC: the fleeing cycle, ids 0x279..0x287
    PlacedObject* idleObject; // 0x5EC: what it shows idle, the object of id 0x268 (g_ratLoadLinks)
    f32 wanderFrameStep;    // 0x5F0: how far it moves wandering before the next frame
    f32 fleeFrameStep;      // 0x5F4: the same fleeing
    MemberObject* group;    // 0x5F8: the member object (class 0x77) or member group (class 0x78) under it, or 0
                            //        (FindOrBuildMemberGroup, the load method); HandleRatObjectEvent sends it a message
    PlacedObject* companionObject; // 0x5FC: the object turned on and off with the rat
    PackedS64 ratLink; // 0x600: its link in the world's list of rats (World::rats' link offset)
    f32 idleTimeMin;        // 0x608: 0.5 at set-up
    f32 idleTimeMax;        // 0x60C: 1.0 at set-up
    f32 wanderRadius;       // 0x610: the radius about initialPos it picks its wander point within
    f32 wanderSpeed;        // 0x614: its speed wandering (UpdateRat)
    f32 fleeSpeed;          // 0x618: its speed fleeing, less near the rat hole (g_ratApproachCurve)
    f32 currentSpeed;       // 0x61C: the speed set each update, which its floor contacts drive it at (ResolveRatContact)
    f32 upwardPush;         // 0x620: the upward speed of a hop when it is stuck
    f32 neighborRadius;     // 0x624: how near another rat must be to flee with it; also how far a rat hole may be
    u8 pad628[0x630 - 0x628];
    Vec4 heading;           // 0x630: the direction it heads in
    Vec4 wanderPoint;       // 0x640: the point mode 1 picks, within wanderRadius of initialPos
    Vec4 frameAdvancePos;   // 0x650: worldPos when the frame last advanced (the start method copies it first): once
                            //        it moves wanderFrameStep or fleeFrameStep from it, the frame advances
    RatHole* hole; // 0x660: the rat hole it flees to (ChooseRatHole), a class 0x7C object
    s32 coinDropCount;      // 0x664: the coins it drops (CoinDropCount), COIN_DROP_ASSISTED at set-up
    s32 coinDropKeepsCountdowns; // 0x668: set, its drop does not advance the assist controller's countdowns
    u8 pad66C[0x670 - 0x66C];
};

typedef char check_Rat[sizeof(Rat) == 0x670 ? 1 : -1];

#endif
