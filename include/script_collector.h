// SPDX-License-Identifier: CC0-1.0
// The script machine's mark-and-sweep garbage collector (script_machine.cpp): the roots, which the
// objects add their scopes and binding lists to, and the stacks of what is marked but not yet
// walked. The pools it collects are entry_pool.h's.
#ifndef SCRIPT_COLLECTOR_H
#define SCRIPT_COLLECTOR_H

#include "common.h"

struct ScriptBindingList;   // script_value.h
struct ScriptCell;          // script_value.h
struct ScriptClosure;       // script_value.h
struct ScriptScope;         // script_builtin.h

#define SCRIPT_ROOT_SCOPE_CAPACITY 320
#define SCRIPT_ROOT_BINDING_LIST_CAPACITY 128
#define SCRIPT_MARKED_SCOPE_CAPACITY 512
#define SCRIPT_MARKED_LIST_CAPACITY 256
#define SCRIPT_MARKED_CLOSURE_CAPACITY 1024

struct ScriptCollector {
    // The roots, kept from one collection to the next: scopes, and objects' custom properties
    s32 rootScopeCount;
    ScriptScope* rootScopes[SCRIPT_ROOT_SCOPE_CAPACITY];
    s32 rootBindingListCount;
    ScriptBindingList* rootBindingLists[SCRIPT_ROOT_BINDING_LIST_CAPACITY];
    // The stacks of a collection: marked values whose contents are still to be marked
    s32 scopeCount;
    ScriptScope* scopes[SCRIPT_MARKED_SCOPE_CAPACITY];
    s32 listCount;
    ScriptCell* lists[SCRIPT_MARKED_LIST_CAPACITY];
    s32 closureCount;
    ScriptClosure* closures[SCRIPT_MARKED_CLOSURE_CAPACITY];
    u8 reserved[4];

    ScriptCollector();
    ~ScriptCollector();
};

#endif
