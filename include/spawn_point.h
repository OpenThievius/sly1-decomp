// SPDX-License-Identifier: CC0-1.0
// SpawnPoint (g_spawnPointClass), a place objects come into play from: Treasure in the Depths'
// tubes, which its crabs leave and carry the chests back to, and Piranha Lake's, which its piranhas
// leap out of.
#ifndef SPAWN_POINT_H
#define SPAWN_POINT_H

#include "collider.h"

struct ChestHuntManager; // chest_hunt_manager.h
struct PointObject;      // point_object.h
struct StateGraph;       // state_graph.h
struct StateWalker;      // state_walker.h

// SpawnPoint::state (SetSpawnPointState); its walker's key for each is in g_spawnPointStateKeys.
enum SpawnPointState {
    SPAWN_POINT_STATE_NONE = -1, // before the first state
    SPAWN_POINT_STATE_IDLE = 0,
    SPAWN_POINT_STATE_ACTIVE = 1,     // something is leaving it, or a crab is backing into it
};

struct SpawnPoint;
struct SpawnPointListLink {
    SpawnPoint* next;
    SpawnPoint* prev;
};

struct SpawnPoint : Collider {
    s32 state;              // a SpawnPointState
    f32 stateStartTime;     // when it was entered
    ChestHuntManager* chestHunt; // the manager whose tube it is; none in Piranha Lake
    StateGraph* stateGraph;
    StateWalker* stateWalker; // follows the state
    PointObject* exitPoint; // the point in front of it that crabs leave by and come back to
    SpawnPointListLink link; // the link in its owner's free or used list (ChestHuntManager, SwampSkiff)
};

typedef char check_SpawnPoint[sizeof(SpawnPoint) == 0x570 ? 1 : -1];

#endif
