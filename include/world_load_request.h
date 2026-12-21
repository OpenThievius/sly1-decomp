// SPDX-License-Identifier: CC0-1.0
// The world load QueueWorldLoad asks for and RunPendingWorldLoad carries out (camera_zone.cpp
// defines both and g_worldLoadRequest; the main loop runs a queued one).
#ifndef WORLD_LOAD_REQUEST_H
#define WORLD_LOAD_REQUEST_H

#include "common.h"
#include "identity_key.h"

// Built at startup: its constructor is ConstructWorldLoadRequest; the static initializer and
// constructor for camera_zone.cpp are ConstructWorldLoadRequestGlobal and
// ConstructWorldLoadRequestGlobalAtStartup.
struct WorldLoadRequest {
    s32 state;              // 1 while a load is queued
    const IdentityKey* key; // the level to load, or 0 to stay (the key of its sector range is
                            // words 0 ^ 5 and 1 ^ 7, KeyId)
    s32 arrivalKeyA;        // the ids FindOrActivateSwitchedCollider starts from
    s32 arrivalKeyB;
    s32 flags;              // WorldLoadFlag bits, handed to EnterLevel (g_worldLoadRequest.flags)
    IdentityKey current;    // the level loaded last (g_worldLoadRequest.current)
    WorldLoadRequest();
};

typedef char check_WorldLoadRequest[sizeof(WorldLoadRequest) == 0x34 ? 1 : -1];

// ReloadLevel's mode: how the level loaded last is entered again.
enum ReloadLevelMode {
    RELOAD_LEVEL_KEEP_LIVES = 0,        // lives and charms kept
    RELOAD_LEVEL_FROM_CHECKPOINT = 1,   // the last checkpoint's flag table restored (StartScreenFadeFromFlagTable)
    RELOAD_LEVEL_RESET_LIVES = 2,       // lives and charms reset (WORLD_LOAD_FLAG_RESET_LIVES)
    RELOAD_LEVEL_NEW_SESSION = 3,       // the whole session reset (WORLD_LOAD_FLAG_NEW_SESSION)
};

#endif
