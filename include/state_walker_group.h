// SPDX-License-Identifier: CC0-1.0
// Role: gathers up to eight StateWalkerObjects (by kind and by id) and gives each and itself a state walker set to one target state.
// Class 0x5D (descriptor g_stateWalkerGroupClass, 0x330 bytes), a placed object (under 0x02) like 0x5C with
// its own table (g_stateWalkerGroupLoadLinks): LoadStateWalkerGroup loads the common block and registers it,
// StartStateWalkerGroup does the same after loading. Written for this project from what retail's code
// does (matching/config/us/classes.tsv).
//
// StartStateWalkerGroup reads the ids of the objects it works on from a list and collects them with the
// ones found in the level (class 0x5C), then gives each a handle and the whole object one.
#ifndef STATE_WALKER_GROUP_H
#define STATE_WALKER_GROUP_H

#include "placed_object.h"

struct StateWalkerObject; // state_walker_object.h
struct BufferedStream;

struct StateWalkerGroup : PlacedObject {
    s32 flagMask;           // 0x2D0: tested against the global's flags (0x448) to choose 0x22F or 0x22E
    StateGraph* graph;      // 0x2D4: what the handle at 0x2D8 is made from
    StateWalker* walker;    // 0x2D8: the object's own handle
    s32 idCount;            // 0x2DC: ids in the list below
    s32 ids[8];             // 0x2E0: ids of the objects to collect
    s32 objectCount;        // 0x300: objects collected
    StateWalkerObject* objects[8]; // 0x304: the objects (found by kind 0x5C, then by id)
    u8 pad324[0x330 - 0x324];
};

typedef char check_StateWalkerGroup[sizeof(StateWalkerGroup) == 0x330 ? 1 : -1];

void LoadStateWalkerGroup(StateWalkerGroup* self, BufferedStream* stream);  // 0x5D slot 10 (load)
void StartStateWalkerGroup(StateWalkerGroup* self);                         // 0x5D slot 16 (after loading)

#endif
