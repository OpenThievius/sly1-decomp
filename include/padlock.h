// SPDX-License-Identifier: CC0-1.0
// Class 0x5C (descriptor g_padlockClass, 0x2E0 bytes), a padlock of a key lock (0x5D, key_lock.h):
// a placed object (under 0x02) that the key lock gathers and gives a state walker. In the key
// scene (HandlePlayerNotification) a key effect flies to its keyTarget, and as many padlocks as
// keys found open (KEY_LOCK_OPEN_ALL when every key is found, else KEY_LOCK_OPEN_SOME) while the
// rest show KEY_LOCK_MISSING. Its own methods only resolve its links: LoadPadlock its state graph
// (g_padlockLoadLinks), StartPadlock its keyTarget (g_padlockStartLinks). Written for this project
// from what the game's code does.
#ifndef PADLOCK_H
#define PADLOCK_H

#include "placed_object.h"
struct BufferedStream;

struct Padlock : PlacedObject {
    StateGraph* stateGraph; // 0x2D0: what its state walker is made from (StartKeyLock)
    StateWalker* walker;    // 0x2D4: its state walker (StartKeyLock)
    PlacedObject* keyTarget; // 0x2D8: the object of link id 0x22D (g_padlockStartLinks): where the
                            //        key scene's key effects fly to and from (HandlePlayerNotification)
    u8 pad2DC[0x2E0 - 0x2DC];
};

typedef char check_Padlock[sizeof(Padlock) == 0x2E0 ? 1 : -1];

void LoadPadlock(Padlock* self, BufferedStream* stream);  // 0x5C's load
void StartPadlock(Padlock* self);                         // 0x5C's start (after loading)

#endif
