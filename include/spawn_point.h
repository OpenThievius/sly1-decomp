// SPDX-License-Identifier: CC0-1.0
// Class 0x44 (descriptor g_spawnPointClass, 0x570 bytes), a direct child of class 0x03: a spawn
// point, a place objects come into play from. The chest hunt's crabs leave from and come back to
// one (its crab tubes, ResolveChestHuntManagerLinks, ReleaseCrabFromTube), and Piranha Lake's swamp
// skiff puts its piranhas at one (StartSwampSkiff, SpawnPiranhaAtRandomNode). It has two states, 0
// idle and 1 in use, and an animation state graph whose walker follows the state. Written for this
// project from what the game's code does; one struct. Its descriptor has class 0x03's slots
// (desc03()).
#ifndef SPAWN_POINT_H
#define SPAWN_POINT_H

#include "collider.h"

// Eight bytes its copy method keeps across the copy, read as one unaligned doubleword.
struct __attribute__((packed)) PackedWord8 {
    u64 v;
};

struct ChestHuntManager;  // chest_hunt_manager.h

struct SpawnPoint : Collider {
    s32 state;      // 0x550: -1 at set-up (InitSpawnPoint)
    f32 stateTime;  // 0x554: the time of the last state change (SetSpawnPointState); never read
    ChestHuntManager* controller; // 0x558: the chest hunt manager that keeps it in its lists (ResolveChestHuntManagerLinks); no reader
    StateGraph* stateGraph; // 0x55C: its animation state graph (link 0x2AF, the load method; the start method starts a walker on it)
    StateWalker* stateWalker; // 0x560: that walker (CreateStateWalker); SetSpawnPointState moves it to each state's key (g_spawnPointStateKeys)
    BaseObject* anchorChild; // 0x564: the first child of kind 0x7E (the start method)
    union {
        PackedWord8 keptBytes;  // 0x568: kept across the copy method (CopySpawnPoint)
        SpawnPoint* listNext; // 0x568: the link in its owner's free and used lists: ChestHuntManager's freeTubes and usedTubes, or the swamp skiff's freeSpawnNodes and usedSpawnNodes
    };
};

typedef char check_SpawnPoint[sizeof(SpawnPoint) == 0x570 ? 1 : -1];

#endif
