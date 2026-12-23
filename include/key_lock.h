// SPDX-License-Identifier: CC0-1.0
// KeyLock (0x330 bytes): a gate or door Sly opens with the episode's treasure keys, with a padlock
// per key it needs (padlock.h). When he tries a locked one with keys found, a key flies to one
// padlock per key; the lock opens, and its flag in the episode's progress is set, only when every
// padlock has its key (HandlePlayerNotification).
#ifndef KEY_LOCK_H
#define KEY_LOCK_H

#include "placed_object.h"
#include "level_data_ids.h"

struct Padlock;             // padlock.h
struct StateGraph;          // state_graph.h
struct StateWalker;         // state_walker.h

#define KEY_LOCK_MAX_PADLOCKS 8

struct KeyLock : PlacedObject {
    s32 episodeFlag;        // its EpisodeFlag: set once it has been opened
    StateGraph* stateGraph;
    StateWalker* walker;    // its keys are KEY_LOCK_KEY_LOCKED, _OPEN_ALL and _OPEN_SOME
    s32 padlockIdCount;
    s32 padlockIds[KEY_LOCK_MAX_PADLOCKS]; // padlocks outside it
    s32 padlockCount;
    Padlock* padlocks[KEY_LOCK_MAX_PADLOCKS]; // those under it, then those of padlockIds
};

typedef char check_KeyLock[sizeof(KeyLock) == 0x330 ? 1 : -1];

#endif
