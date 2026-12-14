// SPDX-License-Identifier: CC0-1.0
// Class 0x5D (descriptor g_keyLockClass, 0x330 bytes), a key lock: the lock Sly opens with the
// episode's treasure keys (EpisodeRecord::keysFound), a placed object (under 0x02) with up to eight
// padlocks (class 0x5C, padlock.h). StartKeyLock gathers the padlocks under it and those its ids
// name, and gives each and itself a state walker, all open (KEY_LOCK_OPEN_ALL) when the episode
// already has its flag, else locked (KEY_LOCK_LOCKED). Queued on the player
// (QueuePlayerWalkerActivation) while locked, it starts the key scene when keys are found
// (RunPlayerQueuedActivations): a key flies to one padlock per key found, and the lock opens and
// sets its flag in the episode's flags only when every key is found (HandlePlayerNotification).
// LoadKeyLock resolves its state graph (g_keyLockLoadLinks). Written for this project from what
// the game's code does.
#ifndef KEY_LOCK_H
#define KEY_LOCK_H

#include "placed_object.h"

struct Padlock; // padlock.h
struct BufferedStream;

// The keys the state walkers of the lock and its padlocks are set to. StartKeyLock starts every
// walker at KEY_LOCK_OPEN_ALL when the current episode has the lock's flag, else at
// KEY_LOCK_LOCKED; the player's key scene sets the others (HandlePlayerNotification,
// RunPlayerQueuedActivations).
enum KeyLockState {
    KEY_LOCK_LOCKED = 0x22E,    // the lock waits for Sly
    KEY_LOCK_OPEN_ALL = 0x22F,  // every key found: the lock and each padlock open
    KEY_LOCK_OPEN_SOME = 0x230, // a padlock given a key, or the lock, while keys are still missing
    KEY_LOCK_MISSING = 0x231,   // a padlock whose key is not found yet
};

struct KeyLock : PlacedObject {
    s32 flagMask;           // 0x2D0: its flag in the episode's flags (SetKeyLockMaskBit): tested to choose the walkers' first key;
                            //        the player's key scene sets it there when every key is found
    StateGraph* graph;      // 0x2D4: what its state walker is made from (g_keyLockLoadLinks)
    StateWalker* walker;    // 0x2D8: its own state walker (StartKeyLock)
    s32 idCount;            // 0x2DC: ids in the list below
    s32 ids[8];             // 0x2E0: ids of further padlocks (AddKeyLockId)
    s32 objectCount;        // 0x300: how many padlocks it has
    Padlock* objects[8]; // 0x304: its padlocks (those under it, found by kind 0x5C, then those ids names)
    u8 pad324[0x330 - 0x324];
};

typedef char check_KeyLock[sizeof(KeyLock) == 0x330 ? 1 : -1];

void LoadKeyLock(KeyLock* self, BufferedStream* stream);  // 0x5D's load
void StartKeyLock(KeyLock* self);                         // 0x5D's start (after loading)

#endif
