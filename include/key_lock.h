// SPDX-License-Identifier: CC0-1.0
// KeyLock (descriptor g_keyLockClass, 0x330 bytes), a key lock: the lock Sly opens with the
// episode's treasure keys (EpisodeRecord::keysFound), a placed object (under PlacedObject) with up
// to eight padlocks (Padlock.h). StartKeyLock gathers the padlocks under it and those its ids name,
// and gives each and itself a state walker, all open (KEY_LOCK_OPEN_ALL) when the episode already
// has its flag, else locked (KEY_LOCK_LOCKED). Queued on the player (QueuePlayerWalkerActivation)
// while locked, it starts the key scene when keys are found (RunPlayerQueuedActivations): a key
// flies to one padlock per key found, and the lock opens and sets its flag in the episode's flags
// only when every key is found (HandlePlayerNotification). LoadKeyLock resolves its state graph
// (g_keyLockLoadLinks).
#ifndef KEY_LOCK_H
#define KEY_LOCK_H

#include "placed_object.h"
#include "level_ids.h"

struct Padlock; // padlock.h
struct BufferedStream;

// The most padlocks and padlock ids a key lock lists.
#define KEY_LOCK_MAX_PADLOCKS 8

struct KeyLock : PlacedObject {
    s32 flagMask;           // its flag in the episode's flags (SetKeyLockMaskBit): tested to choose the walkers' first key;
                            //        the player's key scene sets it there when every key is found
    StateGraph* graph;      // what its state walker is made from (g_keyLockLoadLinks)
    StateWalker* walker;    // its own state walker (StartKeyLock)
    s32 idCount;            // ids in the list below
    s32 ids[KEY_LOCK_MAX_PADLOCKS]; // ids of further padlocks (AddKeyLockId)
    s32 objectCount;        // how many padlocks it has
    Padlock* objects[KEY_LOCK_MAX_PADLOCKS]; // its padlocks (those under it, found by kind 0x5C, then those ids names)
};

typedef char check_KeyLock[sizeof(KeyLock) == 0x330 ? 1 : -1];

#endif
