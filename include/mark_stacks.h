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
    s32 tag;                // a node's tag, a keyed value's key, a scope's parent count
    MarkEntry* payload;     // a node's payload, a keyed value's tag, a scope's first parent
    MarkEntry* next;        // a node's next, a keyed value's payload, a scope's second parent
    MarkEntry* nextKeyed;   // a keyed value's next, a scope's third parent
    MarkEntry* fourthParent; // a scope's fourth parent, read by DrainMarkStacks's walk of the parents from payload
    MarkEntry* keyedChain;  // a scope's variables
};

// A tag 0x1F payload as the collector reads it: the function record EvalScriptLambda makes, with
// its defining scope, its chain of parameter nodes, its parameter count, whether it takes the rest
// of the arguments as a list, and its body.
struct MarkRecord {
    MarkEntry* scope;
    MarkEntry* nodes;
    s32 paramCount;
    s32 takesRest;
    MarkEntry* body;
};

// g_markStacks: the collector's roots and its three mark stacks. Each is a count followed by its
// items; ResetMarkRoots clears the two root counts, CollectScriptPools the three stack counts.
struct MarkStacks {
    s32 rootCount;              // AddUniqueMarkRoot
    MarkEntry* roots[0x140];
    s32 listCount;              // AddMarkRootList
    KeyedScriptValueList* lists[0x80];
    s32 objectCount;            // PushMarkObject, PopMarkObject
    MarkEntry* objects[0x200];
    s32 chainCount;             // PushMarkChain, PopMarkChain
    MarkEntry* chains[0x100];
    s32 recordCount;            // PushMarkRecord, PopMarkRecord
    MarkRecord* records[0x400];
    u8 reserved[4];             // to the label's end
    MarkStacks();
    ~MarkStacks();
};

#endif
