// SPDX-License-Identifier: CC0-1.0
// Class 0x41 (descriptor g_objectGathererClass, 0x670 bytes), an object with collision that gathers the
// objects of ids 0x269..0x287 around it when it is loaded (LoadObjectGatherer) and keeps a record
// for one of them (FindOrBuildMemberGroup) at 0x5F8. Written for this project from what retail's code
// does (matching/config/us/classes.tsv; src/game/object_gatherer.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset.
#ifndef OBJECT_GATHERER_H
#define OBJECT_GATHERER_H

#include "collider.h"

// A list link (next and previous) as CopyObjectGatherer (slot 9) keeps it across the copy, read as
// one unaligned doubleword.
struct __attribute__((packed)) PackedS64 {
    s64 v;
};

// ObjectGatherer::state (SetObjectGathererState, UpdateObjectGatherer).
enum ObjectGathererState {
    GATHERER_STATE_NONE = -1,   // before the first state is set (StartObjectGatherer)
    GATHERER_STATE_IDLE = 0,    // stands still for idleTimeMin..idleTimeMax seconds
    GATHERER_STATE_WANDER = 1,  // runs to a random point within wanderRadius of initialPos
    GATHERER_STATE_FLEE = 2,    // runs to the hiding place chosen away from the active collider
    GATHERER_STATE_CAUGHT = 3,  // hit: drops its coins and leaves the world
    GATHERER_STATE_HIDDEN = 4,  // inside the hiding place: suspended, not drawn
};

struct ObjectGatherer : Collider {
    s32 state;              // 0x550: ObjectGathererState; GATHERER_STATE_NONE at set-up (StartObjectGatherer, slot 16)
    f32 modeStartTime;      // 0x554: g_gameClock[1] when the mode last changed (SetObjectGathererState)
    f32 modeEndTime;        // 0x558: when the mode next changes
    f32 nextSoundTime;      // 0x55C: slot 0 (InitObjectGatherer) stores RandomGaussian of the clock
    s32 ring;               // 0x560: which of the found objects the ring is on (ApplyObjectGathererLodObject)
    s32 lowCount;           // 0x564: how many of lowObjects are filled (slot 10, LoadObjectGatherer)
    PlacedObject* lowObjects[16]; // 0x568: the found objects of ids 0x269..0x278
    s32 highCount;          // 0x5A8: how many of highObjects are filled
    PlacedObject* highObjects[16]; // 0x5AC: those of ids 0x279..0x287
    PlacedObject* lodObject; // 0x5EC: the object of id 0x268 (g_objectGathererLoadLinks)
    f32 ringStepInStateOne; // 0x5F0: how far the point moves before the ring advances in state 1
    f32 ringStepInStateTwo; // 0x5F4: the same in state 2
    void* group;            // 0x5F8: the record FindOrBuildMemberGroup sets up (slot 10); its first word is the
                            //        object HandleObjectGathererObjectEvent sends a message to
    PlacedObject* companionObject; // 0x5FC: the object turned on and off with the gatherer
    PackedS64 gathererLink; // 0x600: its link in the world's list of gatherers (World::objectGatherers' link offset)
    f32 idleTimeMin;        // 0x608: 0.5 at set-up
    f32 idleTimeMax;        // 0x60C: 1.0 at set-up
    f32 wanderRadius;       // 0x610: the radius mode 1 picks its point within
    f32 state1Speed;        // 0x614: the speed of state 1 (UpdateObjectGatherer)
    f32 state2Speed;        // 0x618: the speed of state 2
    f32 currentSpeed;       // 0x61C: the speed set each update
    f32 upwardPush;         // 0x620: the weight of the upward push
    f32 neighborRadius;     // 0x624: how near another gatherer is sent to state 2
    u8 pad628[0x630 - 0x628];
    Vec4 heading;           // 0x630: the direction it heads in
    Vec4 wanderPoint;       // 0x640: the point mode 1 picks, within wanderRadius of initialPos
    Vec4 ringAdvancePos;    // 0x650: worldPos when the ring last advanced (slot 16 copies it first): once
                            //        it moves ringStepInStateOne (state 1) or ringStepInStateTwo (state 2) from it, the ring advances
    void* candidate;        // 0x660: the candidate object chosen in mode 2
    s32 coinDropCount;      // 0x664: the coins it drops (CoinDropCount), COIN_DROP_ASSISTED at set-up
    s32 coinDropKeepsCountdowns; // 0x668: set, its drop does not advance the assist controller's countdowns
    u8 pad66C[0x670 - 0x66C];
};

typedef char check_ObjectGatherer[sizeof(ObjectGatherer) == 0x670 ? 1 : -1];

#endif
