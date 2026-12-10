// SPDX-License-Identifier: CC0-1.0
// Class 0x38 (descriptor g_flaggedObjectClass, 0x5C0 bytes): a collision object that keeps two small lists
// of the objects it works on, the children of kind 0x83 (A) and 0x7B (B), found by id from its
// level data or from its children (slot 10, CollectChildLists), and one more object (kind 0x74).
// Written for this project from what retail's code does (matching/config/us/classes.tsv).
#ifndef FLAGGED_OBJECT_H
#define FLAGGED_OBJECT_H

#include "collider.h"

struct StateGraph;      // state_graph.h
struct BufferedStream;

struct StateWalker;     // a handle CreateStateWalker makes (state_walker.h)

struct FlaggedObject : Collider {
    s32 nIdsA;              // 0x550: the ids at idsA (ResolveListIds looks each up)
    s32 idsA[4];            // 0x554
    s32 countA;             // 0x564: the objects found (kind 0x83)
    BaseObject* objsA[4];   // 0x568
    s32 nIdsB;              // 0x578
    s32 idsB[4];            // 0x57C
    s32 countB;             // 0x58C: the objects found (kind 0x7B)
    BaseObject* objsB[4];   // 0x590
    s32 childId;            // 0x5A0: the id of the first child of kind 0x74 (-1 until found)
    BaseObject* child;      // 0x5A4: that object
    StateGraph* stateGraph; // 0x5A8: the object of id 0x545 (the loader's table g_flaggedObjectLinks)
    StateWalker* handle;    // 0x5AC: a handle CreateStateWalker makes for f5A8
    s32 flagIndex;          // 0x5B0: an index of the table at g_flagTable (TakeFlagTableIndex)
    s32 ordinal;            // 0x5B4: the world's count at +0x2304 when it was made
    u8 pad5B8[0x5C0 - 0x5B8];
};

typedef char check_FlaggedObject[sizeof(FlaggedObject) == 0x5C0 ? 1 : -1];

void InitFlaggedObject(FlaggedObject* self);                  // slot 0
void CopyFlaggedObject(FlaggedObject* self, FlaggedObject* src); // slot 9
void CollectChildLists(FlaggedObject* self, BufferedStream* stream); // slot 10
void ResolveListIds(FlaggedObject* self);                     // slot 15
void StartFlaggedObject(FlaggedObject* self);                 // slot 16

#endif
