// SPDX-License-Identifier: CC0-1.0
// The script machine's built-in functions (src/main/script_machine.cpp): their shared signature, the
// record of their table, the host function a tag 0x21 value points to, and the scope every
// evaluation runs in. Written for this project from what retail's code does
// (build/swarm/v2/NOTES.md); the value itself is ScriptValue (script_value.h).
#ifndef SCRIPT_BUILTIN_H
#define SCRIPT_BUILTIN_H

#include "common.h"
#include "script_value.h"

struct ScriptScope;

// A built-in: EvalScriptCall calls one as `fn(&result, count, args, scope)` (`jalr` through the
// record's first word, the four arguments in a0..a3) and every built-in returns its first
// argument, as GCC 2.95 returns the address of a class it gives back. `args` holds `count`
// values, 8 bytes apart; `scope` is the scope the call is evaluated in.
typedef ScriptValue* (*ScriptBuiltinFn)(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);

// A record of the built-ins' table: 125 records from g_scriptBuiltins (AddScriptValues's) to 0x259F34;
// retail's second label, D_00259DE8, falls on the count of record 97 (ScheduleScriptCall's, which
// reads it). A tag 0x1D value holds a record's index; EvalScriptCall reads `count` and `rest`,
// evaluates `count` arguments, and when `rest` is set gathers the remaining ones into one tag
// 0x1E chain (tag 0 when there are none) after them.
struct ScriptBuiltin {
    ScriptBuiltinFn fn;           // 0x00: EvalScriptCall calls it
    s32 count;              // 0x04: EvalScriptCall; the arguments evaluated one by one
    s32 rest;               // 0x08: EvalScriptCall; nonzero: the rest as a chain in args[count]
};

typedef char check_ScriptBuiltin[sizeof(ScriptBuiltin) == 0xC ? 1 : -1];

// What a tag 0x21 value points to: a function of the host with its object. EvalScriptCall calls
// `fn(&result, self, count, args)` with `count` arguments; CompareScriptValues compares two by `self`
// and `fn`. Its producer is outside this file; only these three words are read here, so the
// size is not known.
struct ScriptHostCall {
    void* self;             // 0x00: EvalScriptCall, CompareScriptValues
    ScriptValue* (*fn)(ScriptValue* ret, void* self, s32 count, ScriptValue* args);   // 0x04: EvalScriptCall, CompareScriptValues
    s32 count;              // 0x08: EvalScriptCall
};

// A scope: up to four enclosing scopes searched after its own names, and its names as a list of
// KeyedScriptValue (key: the name, value: what it holds). 0x1C bytes from the pool g_scopePool, cleared
// (NewScriptScope); SetScriptScopeParent gives it one enclosing scope, DefineScriptVariable adds a name,
// FindScriptVariable looks one up (`busy` stops the search coming back through a cycle),
// CopyScriptScope copies one.
struct ScriptScope {
    s32 count;              // 0x00: SetScriptScopeParent, FindScriptVariable, CopyScriptScope
    ScriptScope* parents[4];    // 0x04: SetScriptScopeParent, FindScriptVariable, CopyScriptScope (count * 4 bytes)
    KeyedScriptValue* head;       // 0x14: DefineScriptVariable, FindScriptVariable, CopyScriptScope
    s32 busy;               // 0x18: FindScriptVariable
};

typedef char check_ScriptScope[sizeof(ScriptScope) == 0x1C ? 1 : -1];

#endif
