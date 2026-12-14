// SPDX-License-Identifier: CC0-1.0
// The script collector's mark stacks (g_markStacks, script_machine.cpp defines it and its static
// initializer constructs it): the roots and the stacks DrainMarkStacks walks; value.cpp's and
// value_pools.cpp's functions run the collector through CollectScriptPools, and the objects add their
// scopes and keyed value lists as roots. Written for this project from what the game's code does.
#ifndef MARK_STACKS_H
#define MARK_STACKS_H

#include "common.h"

struct KeyedScriptValueList;    // script_value.h

// A pooled entry the collector marks: a scope (ScriptScope: a parent count, up to four parents from
// 0x04, its chain of keyed values at 0x14), a keyed value (KeyedScriptValue: a key, a value at 0x04,
// the next at 0x0C) or a value node (ScriptValueNode: a tag, a payload, the next node at 0x08).
struct MarkEntry {
    s32 tag;                // 0x00: a node's tag, a keyed value's key, a scope's parent count
    MarkEntry* payload;     // 0x04: a node's payload, a keyed value's tag, a scope's first parent
    MarkEntry* next;        // 0x08: a node's next, a keyed value's payload, a scope's second parent
    MarkEntry* nextKeyed;   // 0x0C: a keyed value's next, a scope's third parent
    MarkEntry* fourthParent; // 0x10: a scope's fourth parent, read by DrainMarkStacks's walk of the parents from payload
    MarkEntry* keyedChain;  // 0x14: a scope's variables
};

// A tag 0x1F payload as the collector reads it: the function record EvalScriptLambda makes, with
// its defining scope, its chain of parameter nodes, its parameter count, whether it takes the rest
// of the arguments as a list, and its body.
struct MarkRecord {
    MarkEntry* scope;       // 0x00
    MarkEntry* nodes;       // 0x04
    s32 paramCount;         // 0x08
    s32 takesRest;          // 0x0C
    MarkEntry* body;        // 0x10
};

// g_markStacks: the collector's roots and its three mark stacks. Each is a count followed by its
// items; ResetMarkRoots clears the two root counts, CollectScriptPools the three stack counts.
struct MarkStacks {
    s32 rootCount;              // 0x0000: AddUniqueMarkRoot
    MarkEntry* roots[0x140];    // 0x0004
    s32 listCount;              // 0x0504: AddMarkRootList
    KeyedScriptValueList* lists[0x80]; // 0x0508
    s32 objectCount;            // 0x0708: PushMarkObject, PopMarkObject
    MarkEntry* objects[0x200];  // 0x070C
    s32 chainCount;             // 0x0F0C: PushMarkChain, PopMarkChain
    MarkEntry* chains[0x100];   // 0x0F10
    s32 recordCount;            // 0x1310: PushMarkRecord, PopMarkRecord
    MarkRecord* records[0x400]; // 0x1314
    u8 pad2314[4];              // 0x2314: to the label's end
    MarkStacks();
    ~MarkStacks();
};

extern MarkStacks g_markStacks;

#endif
