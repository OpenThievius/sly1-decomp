// SPDX-License-Identifier: CC0-1.0
// Padlock (0x2E0 bytes): one padlock of a key lock (key_lock.h). In the key scene a treasure key flies
// to it, and it opens, or shows that its key is missing.
#ifndef PADLOCK_H
#define PADLOCK_H

#include "placed_object.h"

struct StateGraph;  // state_graph.h
struct StateWalker; // state_walker.h

struct Padlock : PlacedObject {
    StateGraph* stateGraph;
    StateWalker* walker;    // its keys are the KEY_LOCK_ ones of level_data_ids.h
    PlacedObject* keyTarget; // where the key scene's key flies to
};

typedef char check_Padlock[sizeof(Padlock) == 0x2E0 ? 1 : -1];

#endif
