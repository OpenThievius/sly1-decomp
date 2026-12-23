// SPDX-License-Identifier: CC0-1.0
// What a script calls and where it runs: the built-in functions (script_builtins.cpp), the methods
// of game objects, and the scopes that hold a script's variables. The value itself is ScriptValue
// (script_value.h).
#ifndef SCRIPT_BUILTIN_H
#define SCRIPT_BUILTIN_H

#include "common.h"
#include "script_value.h"

struct ScriptScope;

// The most arguments a call may have, a rest list counting as one.
#define SCRIPT_CALL_MAX_ARGS 32

// A built-in function: takes `count` evaluated arguments and the scope of the call. One with
// optional arguments gets the list of them as its last argument, and `count` includes them.
typedef ScriptValue (*ScriptBuiltinFn)(s32 count, ScriptValue* args, ScriptScope* scope);

// An entry of g_scriptBuiltins.
struct ScriptBuiltin {
    ScriptBuiltinFn fn;
    s32 argCount;           // how many arguments it needs
    s32 takesRest;          // whether it takes further ones, as a list (the empty list when there are none)
};

typedef char check_ScriptBuiltin[sizeof(ScriptBuiltin) == 0xC ? 1 : -1];

// A method of a game object, bound to the object: what a script gets when it reads a PROP_CALLABLE
// property (ReadPropertyValue). The object is a BaseObject, an AnimationPlayer or a StateWalker,
// and each method takes its own class, so both stay untyped here.
typedef ScriptValue (*ScriptMethodFn)(void* self, s32 count, ScriptValue* args);
struct ScriptBoundMethod {
    void* self;
    ScriptMethodFn fn;
    s32 argCount;
};

typedef char check_ScriptBoundMethod[sizeof(ScriptBoundMethod) == 0xC ? 1 : -1];

#define SCRIPT_SCOPE_PARENT_CAPACITY 4

// A scope: the variables defined in it, newest first, and the enclosing scopes to search after
// them. A call's scope has one parent, the scope its function was made in; `import` adds the scope
// of another script entry.
struct ScriptScope {
    s32 parentCount;
    ScriptScope* parents[SCRIPT_SCOPE_PARENT_CAPACITY];
    ScriptBinding* variables;
    s32 searching;          // set while FindScriptVariable is in this scope, so that a cycle of parents ends
};

typedef char check_ScriptScope[sizeof(ScriptScope) == 0x1C ? 1 : -1];

#endif
