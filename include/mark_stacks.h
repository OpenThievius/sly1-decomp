// SPDX-License-Identifier: CC0-1.0
// The script collector's mark stacks (g_markStacks, script_machine.cpp defines it and its static
// initializer constructs it): the roots and the stacks DrainMarkStacks walks; value.cpp's and
// value_pools.cpp's functions run the collector through CollectScriptPools, and the objects add
// their scopes and keyed value lists as roots.
#ifndef MARK_STACKS_H
#define MARK_STACKS_H

#include "common.h"

struct KeyedScriptValueList;    // script_value.h

// A pooled entry the collector marks: a scope (ScriptScope: a parent count, up to four parents,
// its chain of keyed values), a keyed value (KeyedScriptValue: a key, a value, the next) or a
// value node (ScriptValueNode: a tag, a payload, the next node).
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

// The room of the collector's roots, root lists and its three mark stacks (MarkStacks).
#define MARK_ROOT_CAPACITY 320
#define MARK_ROOT_LIST_CAPACITY 128
#define MARK_OBJECT_STACK_CAPACITY 512
#define MARK_CHAIN_STACK_CAPACITY 256
#define MARK_RECORD_STACK_CAPACITY 1024

// g_markStacks: the collector's roots and its three mark stacks. Each is a count followed by its
// items; ResetMarkRoots clears the two root counts, CollectScriptPools the three stack counts.
struct MarkStacks {
    s32 rootCount;              // AddUniqueMarkRoot
    MarkEntry* roots[MARK_ROOT_CAPACITY];
    s32 listCount;              // AddMarkRootList
    KeyedScriptValueList* lists[MARK_ROOT_LIST_CAPACITY];
    s32 objectCount;            // PushMarkObject, PopMarkObject
    MarkEntry* objects[MARK_OBJECT_STACK_CAPACITY];
    s32 chainCount;             // PushMarkChain, PopMarkChain
    MarkEntry* chains[MARK_CHAIN_STACK_CAPACITY];
    s32 recordCount;            // PushMarkRecord, PopMarkRecord
    MarkRecord* records[MARK_RECORD_STACK_CAPACITY];
    u8 reserved[4];             // to the label's end
    MarkStacks();
    ~MarkStacks();
};

#endif
