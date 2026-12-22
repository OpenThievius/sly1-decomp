// SPDX-License-Identifier: CC0-1.0
// Padlock: one of the padlocks of a key lock (key_lock.h), which gives it a state walker. In the
// key scene a key flies to its keyTarget; as many padlocks open as keys are found and the rest
// show KEY_LOCK_MISSING.
#ifndef PADLOCK_H
#define PADLOCK_H

#include "placed_object.h"

struct Padlock : PlacedObject {
    StateGraph* stateGraph; // KEY_LOCK_* states
    StateWalker* walker;
    PlacedObject* keyTarget; // where the key flies to and away from
};

typedef char check_Padlock[sizeof(Padlock) == 0x2E0 ? 1 : -1];

#endif
