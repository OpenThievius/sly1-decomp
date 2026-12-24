// SPDX-License-Identifier: CC0-1.0
// The script entries of a level: read as it loads, each evaluated once in a scope that the objects
// created with its index share.
#include "common.h"
#include "script_value.h"
#include "script_builtin.h"
#include "world.h"
#include "functions/heap.h"
#include "functions/buffered_stream.h"
#include "functions/script_machine.h"
#include "functions/script_entries.h"
#include "functions/script_value.h"
#include "functions/world.h"

// Reads the script entries of a level that is loading, makes the world's script scope with an empty
// list of scheduled calls, and evaluates each entry once in a scope of its own. The objects created with
// an entry's index share its scope as their scriptScope (CreateObject), so what the entry defines
// under a script event's number is their handler of that event.
void LoadScriptEntryTable(World* self, BufferedStream* stream)
{
    ScriptValue emptyList;
    s32 i;
    self->scriptEntryCount = ReadStreamU32(stream);
    self->scriptEntries = (WorldScriptEntry*)AllocateFrontMemory(self->scriptEntryCount * sizeof(WorldScriptEntry));
    s32 nameCount = ReadStreamU32(stream);
    s32 debugBlockCount = ReadStreamU32(stream);
    for (i = 0; i < self->scriptEntryCount; i++) {
        WorldScriptEntry* entry = &self->scriptEntries[i];
        entry->expr = ReadScriptList(stream);
        entry->scope = NULL;
        if (g_scriptStreamHasDebugInfo) {
            SkipStreamString(stream);
            SkipStreamString(stream);
            SkipStreamString(stream);
        }
    }
    if (g_scriptStreamHasDebugInfo) {
        for (s32 name = 0; name < nameCount; name++) {
            SkipStreamString(stream);
        }
        for (s32 block = 0; block < debugBlockCount; block++) {
            SkipStreamString(stream);
        }
    }
    self->scriptScope = NewScriptScope();
    AddScriptRootScope(&g_scriptCollector, self->scriptScope);
    // The names' keys count from 0, so this one is free
    self->scheduledCallsKey = nameCount;
    SetScriptValueTag(&emptyList, SCRIPT_TAG_EMPTY_LIST);
    DefineScriptVariable(self->scriptScope, self->scheduledCallsKey, &emptyList);
    for (i = 0; i < self->scriptEntryCount; i++) {
        ScriptValue result;     // not used
        result = EvalScriptEntry(i, self);
    }
}

// Returns the scope of the world's script entry `index` (null for SCRIPT_ENTRY_NONE) and keeps it from collection.
ScriptScope* GetScriptEntryScope(s32 index, World* self)
{
    if (index == SCRIPT_ENTRY_NONE) {
        return NULL;
    }
    ScriptScope* scope = self->scriptEntries[index].scope;
    if (scope) {
        AddScriptRootScope(&g_scriptCollector, scope);
    }
    return scope;
}

// Evaluates the world's script entry `index` in a new scope, unless it already has one.
ScriptValue EvalScriptEntry(s32 index, World* world)
{
    ScriptValue result;
    if (world->scriptEntries[index].expr && !world->scriptEntries[index].scope) {
        world->scriptEntries[index].scope = NewScriptScope();
        result = EvalScriptExpression(world->scriptEntries[index].expr, world->scriptEntries[index].scope);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}
