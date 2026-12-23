// SPDX-License-Identifier: CC0-1.0
// Crab (descriptor g_crabClass, 0x5C0 bytes), one of Raleigh's crabs of Treasure in the Depths: it
// leaves a tube, chases and grabs a treasure chest and carries it back to a tube (CrabState,
// chest_hunt.cpp).
#ifndef CRAB_H
#define CRAB_H

#include "collider.h"
#include "spawn_point.h"
#include "value_range.h"

struct ChestHuntManager;  // chest_hunt_manager.h
struct TriggeredEffect;   // triggered_effect.h
struct TreasureChest;     // treasure_chest.h
struct AnimationPlayer;   // pose_source.h
struct StateGraph;        // state_graph.h
struct StateWalker;       // state_walker.h

struct Crab;
struct CrabListLink {
    Crab* next;
    Crab* prev;
};

struct Crab : Collider {
    s32 state;              // a CrabState, -1 at set-up
    f32 stateStartTime;     // when it was entered
    ChestHuntManager* chestHunt; // the manager it belongs to
    TreasureChest* chest;   // the chest it is after or carries
    SpawnPoint* tube;       // the tube it came out of, then the one it carries its chest to
    f32 maxSpeed;           // the fastest it moves
    f32 maxTurn;            // the fastest it turns, in radians a second
    Vec4 roamPoint;         // where it heads while wandering
    f32 nextRoamTime;       // when it picks another
    ValueRange roamWait;    // the wait between two, 1 to 2.5 s at set-up
    Animation* roamAnimation; // the clips of its states (SetCrabState)
    Animation* carryAnimation;
    Animation* grabAnimation;
    Animation* hitAnimation;
    AnimationPlayer* animationPlayer; // the player of the state's clip
    StateGraph* huntLostGraph; // the graph a crab without a chest runs once the hunt is lost
    StateGraph* huntWonGraph; // the graph every active crab runs once it is won
    StateWalker* graphWalker; // the walker on either
    TriggeredEffect* hitEffect; // goes off when it is hit
    CrabListLink crabLink;  // the link in the manager's activeCrabs or spareCrabs
};

typedef char check_Crab[sizeof(Crab) == 0x5C0 ? 1 : -1];

#endif
