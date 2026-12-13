// SPDX-License-Identifier: CC0-1.0
// The script machine's built-in functions (src/game/script_builtins.cpp): their shared signature, the
// record of their table, the host function a tag 0x21 value points to, and the scope every
// evaluation runs in. Written for this project from what retail's code does; the value itself is
// ScriptValue (script_value.h).
#ifndef SCRIPT_BUILTIN_H
#define SCRIPT_BUILTIN_H

#include "common.h"
#include "script_value.h"

struct ScriptScope;

// A built-in: EvalScriptCall calls one through the record's first word and takes the value it
// gives back. `args` holds `count` values, 8 bytes apart; `scope` is the scope the call is
// evaluated in.
typedef ScriptValue (*ScriptBuiltinFn)(s32 count, ScriptValue* args, ScriptScope* scope);

// A record of the built-ins' table: 125 records from g_scriptBuiltins (AddScriptValues's) to 0x259F34;
// retail's second label, D_00259DE8, falls on the count of record 97 (ScheduleScriptCall's, which
// reads it). A tag 0x1D value holds a record's index; EvalScriptCall reads `count` and `rest`,
// evaluates `count` arguments, and when `rest` is set gathers the remaining ones into one tag
// 0x1E chain (tag 0 when there are none) after them.
struct ScriptBuiltin {
    ScriptBuiltinFn fn;     // 0x00: EvalScriptCall calls it
    s32 count;              // 0x04: EvalScriptCall; the arguments evaluated one by one
    s32 rest;               // 0x08: EvalScriptCall; nonzero: the rest as a chain in args[count]
};

typedef char check_ScriptBuiltin[sizeof(ScriptBuiltin) == 0xC ? 1 : -1];

// What a tag 0x21 value points to (ScriptValue::host): an object's script function bound to the
// object. EvalScriptCall calls `fn(self, count, args)` with `count` arguments; CompareScriptValues
// compares two by `self` and `fn`. ReadPropertyValue makes one (a 12-byte entry of g_hostCallPool,
// NewScriptHostCall) when a script reads a PROP_CALLABLE property: the object, the descriptor's
// method and argCount. The object is any tag 0x20 value a script reads a property of
// (GetObjectProperty, through DispatchScriptObjectProperty): an object of the BaseObject family,
// an AnimationPlayer (class head 0x92) or a StateWalker (class head 0x93), none of a common type;
// the id of the class head at its first word picks the property table (FindPropertyDescriptor),
// and each table's methods take their own class (TestScriptObjectOfKind a BaseObject,
// ClearScriptAimHold a PlacedObject, the 0x92 and 0x93 tables' an AnimationPlayer or a
// StateWalker), cast to `sptr`. So the object and fn's first parameter stay untyped.
typedef ScriptValue (*ScriptHostFn)(void* self, s32 count, ScriptValue* args);
struct ScriptHostCall {
    void* self;             // 0x00: the object the property was read from, of one of the three kinds above (EvalScriptCall passes it to fn, CompareScriptValues compares it)
    ScriptHostFn fn;        // 0x04: PropertyDescriptor::method (EvalScriptCall, CompareScriptValues)
    s32 count;              // 0x08: PropertyDescriptor::argCount, the arguments EvalScriptCall evaluates
};

// A scope: up to four enclosing scopes searched after its own names, and its names as a list of
// KeyedScriptValue (key: the name, value: what it holds). 0x1C bytes from the pool g_scopePool, cleared
// (NewScriptScope); SetScriptScopeParent gives it one enclosing scope, DefineScriptVariable adds a name,
// FindScriptVariable looks one up (`busy` stops the search coming back through a cycle),
// CopyScriptScope copies one.
struct ScriptScope {
    s32 count;              // 0x00: SetScriptScopeParent, FindScriptVariable, CopyScriptScope
    ScriptScope* parents[4]; // 0x04: SetScriptScopeParent, FindScriptVariable, CopyScriptScope (count * 4 bytes)
    KeyedScriptValue* head; // 0x14: DefineScriptVariable, FindScriptVariable, CopyScriptScope
    s32 busy;               // 0x18: FindScriptVariable
};

typedef char check_ScriptScope[sizeof(ScriptScope) == 0x1C ? 1 : -1];

#endif
