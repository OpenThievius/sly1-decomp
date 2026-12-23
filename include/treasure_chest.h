// SPDX-License-Identifier: CC0-1.0
// TreasureChest (g_treasureChestClass), a treasure chest of Treasure in the Depths: the chest hunt
// manager drops it in, it sinks trailing bubbles, and hitLimit shots break it open, which counts it;
// a crab may grab it and carry it off.
#ifndef TREASURE_CHEST_H
#define TREASURE_CHEST_H

#include "collider.h"
#include "effect_spawner.h"
#include "shapes.h"

struct ChestHuntManager; // chest_hunt_manager.h
struct Crab;             // crab.h
struct TriggeredEffect;  // triggered_effect.h
struct StateGraph;       // state_graph.h
struct StateWalker;      // state_walker.h

struct TreasureChest;
struct TreasureChestListLink {
    TreasureChest* next;
    TreasureChest* prev;
};

struct TreasureChest : Collider {
    s32 state;              // a TreasureChestState (chest_hunt.cpp): the hits it has taken, -1 at set-up
    f32 stateStartTime;     // when it last changed
    ChestHuntManager* chestHunt; // the manager that dropped it
    Crab* crab;             // the crab after it or carrying it
    StateGraph* stateGraph;
    StateWalker* stateWalker; // follows the state (g_treasureChestStateKeys)
    s32 hitLimit;           // the hits that break it open: 8 at set-up, 4 in the level
    f32 recoverDelay;       // how long after a hit it forgets it, 1 s at set-up
    f32 hitInterval;        // how long after a hit it takes no other, 0.2 s at set-up
    TriggeredEffect* breakEffect; // the effects of its breaking open
    EffectSpawner* bubbleSpawner; // the bubbles it trails while it sinks
    ParticleRange bubbleRate; // the spawner's rate as loaded
    PaddedQuadratic bubbleRateCurve; // the share of that rate by the fall speed
    TreasureChestListLink chestLink; // the link in the manager's claimedChests, waitingChests or spareChests
    u8 reserved[8];
};

typedef char check_TreasureChest[sizeof(TreasureChest) == 0x5B0 ? 1 : -1];

#endif
