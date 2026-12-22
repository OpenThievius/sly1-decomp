// SPDX-License-Identifier: CC0-1.0
// KeyLock: the lock Sly opens with the episode's treasure keys, with a padlock for each key it
// takes (padlock.h). While he stands at it with keys (QueuePlayerWalkerActivation) a key flies to
// one padlock per key found, and the lock opens and sets its flag in the episode's flags once every
// key is found (HandlePlayerNotification). A lock whose flag is set starts open.
#ifndef KEY_LOCK_H
#define KEY_LOCK_H

#include "placed_object.h"
#include "level_ids.h"

struct Padlock;             // padlock.h

#define KEY_LOCK_MAX_PADLOCKS 8

struct KeyLock : PlacedObject {
    s32 episodeFlag;           // its bit in EpisodeRecord::flags
    StateGraph* graph;      // KEY_LOCK_* states
    StateWalker* walker;
    s32 padlockIdCount;
    s32 padlockIds[KEY_LOCK_MAX_PADLOCKS]; // the ids of padlocks that are not under it
    s32 padlockCount;
    Padlock* padlocks[KEY_LOCK_MAX_PADLOCKS]; // those under it, then those of the ids
};

typedef char check_KeyLock[sizeof(KeyLock) == 0x330 ? 1 : -1];

#endif
