// SPDX-License-Identifier: CC0-1.0
// Class 0x44 (descriptor g_spawnPointClass, 0x570 bytes), a direct child of class 0x03: a spawn
// point, a place objects come into play from. The chest hunt's crabs leave from and come back to
// one (its crab tubes, ResolveChestHuntManagerLinks, ReleaseCrabFromTube), and Piranha Lake's swamp
// skiff puts its piranhas at one (StartSwampSkiff, SpawnPiranhaAtRandomNode). It has two states
// (SpawnPointState) and an animation state graph whose walker follows the state. Written for this
// project from what the game's code does; one struct. Its descriptor has class 0x03's slots
// (ColliderDescriptor).
#ifndef SPAWN_POINT_H
#define SPAWN_POINT_H

#include "collider.h"
#include "unaligned_word.h"

struct ChestHuntManager;  // chest_hunt_manager.h

// SpawnPoint::state (SetSpawnPointState); its walker's key for each is g_spawnPointStateKeys'.
enum SpawnPointState {
    SPAWN_POINT_IDLE = 0,
    SPAWN_POINT_ACTIVE = 1,     // in use: a crab leaves it (ReleaseCrabFromTube) or docks onto it
                                // (ActivateCrabTube), or a piranha comes out of it
};

struct SpawnPoint : Collider {
    s32 state;      // a SpawnPointState, -1 at set-up (InitSpawnPoint)
    f32 stateTime;  // the time of the last state change (SetSpawnPointState); never read
    ChestHuntManager* controller; // the chest hunt manager that keeps it in its lists (ResolveChestHuntManagerLinks); no reader
    StateGraph* stateGraph; // its animation state graph (link 0x2AF, the load method; the start method starts a walker on it)
    StateWalker* stateWalker; // that walker (CreateStateWalker); SetSpawnPointState moves it to each state's key (g_spawnPointStateKeys)
    BaseObject* anchorChild; // the first child of kind 0x7E (the start method)
    union {
        UnalignedDword keptBytes; // kept across the copy method (CopySpawnPoint)
        SpawnPoint* listNext; // the link in its owner's free and used lists: ChestHuntManager's freeTubes and usedTubes, or the swamp skiff's freeSpawnNodes and usedSpawnNodes
    };
};

typedef char check_SpawnPoint[sizeof(SpawnPoint) == 0x570 ? 1 : -1];

#endif
