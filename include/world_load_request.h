// SPDX-License-Identifier: CC0-1.0
// A world to load (g_worldLoadRequest): QueueWorldLoad asks for it and the main loop carries it out
// (RunPendingWorldLoad, world_load.cpp).
#ifndef WORLD_LOAD_REQUEST_H
#define WORLD_LOAD_REQUEST_H

#include "common.h"
#include "disc_file_key.h"

struct WorldLoadRequest {
    s32 state;              // 1 while a load is queued
    const DiscFileKey* key; // the level to load, or 0 to stay in this one
    s32 arrivalPointId;     // the object Sly arrives at, or OBJECT_ID_NONE for the level's start
    s32 arrivalScopeId;     // the object it is searched for in, or OBJECT_ID_NONE for the whole level
    s32 flags;              // WorldLoadFlag bits, most of them for EnterLevel
    DiscFileKey current;    // the level loaded last
    WorldLoadRequest();
};

typedef char check_WorldLoadRequest[sizeof(WorldLoadRequest) == 0x34 ? 1 : -1];

// ReloadLevel's mode: how the current level is entered again.
enum ReloadLevelMode {
    RELOAD_LEVEL_KEEP_LIVES = 0,        // with the lives and charms Sly has
    RELOAD_LEVEL_FROM_CHECKPOINT = 1,   // from the last checkpoint, without loading it again
    RELOAD_LEVEL_RESET_LIVES = 2,       // with new lives and charms
    RELOAD_LEVEL_NEW_SESSION = 3,       // as if the game had just been started
};

#endif
