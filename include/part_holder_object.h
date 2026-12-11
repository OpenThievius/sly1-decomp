// SPDX-License-Identifier: CC0-1.0
// Class 0x6A (descriptor g_partHolderObjectClass, 0x300 bytes), a placed object (class 0x02) with nine
// objects of its own, found through the table g_partHolderLinks after loading. Written for this
// project from what retail's code does (matching/config/us/classes.tsv).
//
// Fields follow the parent's 0x2D0 bytes and end at the descriptor's size; they are named for
// what the code does with them; step 6 of the roadmap may rename them.
#ifndef PART_HOLDER_OBJECT_H
#define PART_HOLDER_OBJECT_H

#include "placed_object.h"

typedef void (*PartFn)(void* self);

// One of its objects, seen as its class descriptor read as words; StartPartHolder calls only word 6
// (+0x18), the descriptor's addToParent (slot 2, BaseObjectDescriptor).
struct PartObject { PartFn* descriptor; };

// 0x6A: after loading (slot 16, StartPartHolder), the holders 0x515..0x519 (episodes 1 to 5, [inference] on the
// hideout's map) add to the world each of their parts whose progress is done: part i for level i of
// the episode (its key found, or for a level without a key, visited), the ninth for the boss.
struct PartHolderObject : PlacedObject {
    PartObject* parts[9];       // 0x2D0: objects 0x51A to 0x522
    u8 pad2F4[0x300 - 0x2F4];
};

typedef char check_PartHolderObject[sizeof(PartHolderObject) == 0x300 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void StartPartHolder(PartHolderObject* self);                       // 0x6A slot 16

#endif
