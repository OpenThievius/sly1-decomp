// SPDX-License-Identifier: CC0-1.0
// The world load QueueWorldLoad asks for and RunPendingWorldLoad carries out (on_off_object.cpp
// defines both and g_worldLoadRequest; the main loop runs a queued one).
#ifndef WORLD_LOAD_REQUEST_H
#define WORLD_LOAD_REQUEST_H

#include "common.h"
#include "identity_key.h"

// Built at startup: its constructor is ConstructWorldLoadRequest; the compiler's initializer and
// constructor for on_off_object.cpp are ConstructWorldLoadRequestGlobal and
// ConstructWorldLoadRequestGlobalAtStartup (layout/us/generated.tsv).
struct WorldLoadRequest {
    s32 state;              // 0x00: 1 while a load is queued
    IdentityKey* key;       // 0x04: the level to load, or 0 to stay (the key of its sector range is
                            // words 0 ^ 5 and 1 ^ 7, KeyId)
    s32 arrivalKeyA;        // 0x08: the ids FindOrActivateSwitchedCollider starts from
    s32 arrivalKeyB;        // 0x0C
    s32 flags;              // 0x10: WorldLoadFlag bits, handed to EnterLevel (g_worldLoadFlags)
    IdentityKey current;    // 0x14: the level loaded last (g_loadedLevelKey)
    WorldLoadRequest();
};

typedef char check_WorldLoadRequest[sizeof(WorldLoadRequest) == 0x34 ? 1 : -1];

extern WorldLoadRequest g_worldLoadRequest;

#endif
