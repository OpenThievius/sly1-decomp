// SPDX-License-Identifier: CC0-1.0
// The script machine's evaluator, scopes and collector, 0x118D48 to 0x11AE78 (its .rodata from
// 0x249200, its .data from 0x259F38 to 0x25C250; no .bss): the special forms EvalScriptVariable
// to EvalScriptImportScope and EvalScriptExpression, which dispatches to them by the expression's
// kind; the scope chain (SetScriptScopeParent to ReleaseScriptScope); the collector's roots and
// mark stacks (g_markStacks) with CollectScriptPools; and the static initializer, which constructs
// g_markStacks. The evaluator and its handlers take an expression (a chain of ScriptValueNode) and
// the scope, and return the value; the built-ins EvalScriptCall calls are in script_builtins.cpp.
// Its .rodata provably starts a file: EvalScriptAssert's message "Splice assert: " lies on 16 at
// 0x249200 after 12 zero bytes following GetScriptVectorElement's jump table (ending at
// 0x2491F4), where a string literal of the same file, aligned to 8, would lie at 0x2491F8 (as one
// file built whole with the literal puts it); the zeros are the linker's padding. Its end is
// proved by retail's constructor list (g_constructorList), which names its _GLOBAL_$I$ (0x11AE38). Its
// start in the code is a choice: the data allows any start after GetScriptVectorElement
// (0x1159B8) up to EvalScriptAssert (0x118F48), the string's reader; the cut is at
// EvalScriptVariable (0x118D48), where the evaluator begins after the built-ins and their
// quadword helpers. Its .data starts with g_markStacks, built by this file's static initializer
// (the 4 zero bytes before it pad to its 8); where the built-ins' table goes is a choice
// (script_builtins.cpp). The name is ours, after its role.
#include "common.h"
#include "entry_pool.h"
#include "world.h"
#include "script_value.h"
#include "script_builtin.h"
#include "queued_call.h"
#include "functions/base_object.h"
#include "functions/heap.h"
#include "functions/object_properties.h"
#include "functions/text_format.h"
#include "functions/value_pools.h"
#include "functions/script_builtins.h"

// The mark stacks of the collector (DrainMarkStacks walks them; value.cpp's functions run it through
// CollectScriptPools). Its constructor (ConstructMarkStacks) and destructor (DestructMarkStacks) are defined below at
// their places; the compiler's initializer, constructor and destructor for this file are
// ConstructScriptMachineStatics, ConstructScriptMachineStaticsAtStartup and DestroyScriptMachineStaticsAtExit (layout/us/generated.tsv).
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

// The pools (value.cpp).
extern EntryPool g_valueNodePool;
extern EntryPool g_scopePool;
extern EntryPool g_keyedValuePool;
extern EntryPool g_functionRecordPool;
extern EntryPool g_hostCallPool;

extern "C" void* FillMemory(void* p, s32 value, s32 size);

// The built-ins' table (script_builtins.cpp), which EvalScriptCall calls through.
extern ScriptBuiltin g_scriptBuiltins[];

// The evaluator (EvalScriptExpression) and the handlers it dispatches to by the expression's kind.
ScriptValue EvalScriptVariable(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptAssign(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptDefine(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptAssert(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptIf(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptOr(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptCond(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptCase(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptLet(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptWhile(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptLambda(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptBody(ScriptValueNode* list, ScriptScope* scope);
ScriptValue EvalScriptSequence(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptCall(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptImportScope(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptExpression(ScriptValueNode* expr, ScriptScope* scope);

// The scopes.
void SetScriptScopeParent(ScriptScope* scope, ScriptScope* parent);
void AddScriptScopeParent(ScriptScope* scope, ScriptScope* parent);
ScriptValue DefineScriptVariable(ScriptScope* scope, s32 key, ScriptValue* value);
ScriptValue AssignScriptVariable(ScriptScope* scope, s32 key, ScriptValue* value);
s32 LookupScriptVariable(ScriptScope* scope, s32 key, s32 flag, ScriptValue* out);
ScriptValue* FindScriptVariable(ScriptScope* scope, s32 key, s32 flag);
void CopyScriptScope(ScriptScope* src, ScriptScope* dst);
ScriptScope* NewScriptScope(void);
void ReleaseScriptScope(void);

// The collector.
void ResetMarkRoots(MarkStacks* self);
void ShutDownMarkRoots(MarkStacks* stacks);
void AddUniqueMarkRoot(MarkStacks* self, MarkEntry* value);
void AddMarkRootList(MarkStacks* self, KeyedScriptValueList* list);
void PushMarkObject(MarkStacks* self, MarkEntry* value);
MarkEntry* PopMarkObject(MarkStacks* self);
void PushMarkChain(MarkStacks* self, MarkEntry* value);
MarkEntry* PopMarkChain(MarkStacks* self);
void PushMarkRecord(MarkStacks* self, MarkRecord* value);
MarkRecord* PopMarkRecord(MarkStacks* self);
void MarkPoolLiveEnds(MarkStacks* stacks);
void DrainMarkStacks(MarkStacks* self);
void CollectScriptPools(MarkStacks* self);

MarkStacks g_markStacks;

// Evaluator for a variable node (its int is the variable's key): looks the key up through the
// scope chain and gives back its value.
ScriptValue EvalScriptVariable(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue value;
    LookupScriptVariable(scope, expr->value.i, 1, &value);
    return value;
}

// Evaluator for an assignment (set! name value): evaluates the value, stores it into the existing
// variable of that key in the scope chain (AssignScriptVariable) and gives back what that gives.
ScriptValue EvalScriptAssign(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* op = expr->value.node;
    ScriptValueNode* name = op->next;
    result = EvalScriptExpression(name->next, scope);
    result = AssignScriptVariable(scope, name->value.i, &result);
    return result;
}

// Evaluator for a definition (define name value): evaluates the value and defines a new variable
// of that key in the innermost scope (DefineScriptVariable), giving back what that gives.
ScriptValue EvalScriptDefine(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* op = expr->value.node;
    ScriptValueNode* name = op->next;
    result = EvalScriptExpression(name->next, scope);
    result = DefineScriptVariable(scope, name->value.i, &result);
    return result;
}

// The script's assert form (assert condition (message...)): evaluates the condition and, when its
// word is zero, prints "Splice assert: " (PrintFormatted) and hands the message's first argument,
// unevaluated, to IgnoreScriptArgument, which drops it. Either way it gives back the empty result.
ScriptValue EvalScriptAssert(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* op = expr->value.node;
    ScriptValueNode* condition = op->next;
    ScriptValueNode* message = condition->next;
    result = EvalScriptExpression(condition, scope);
    if (result.i == 0) {
        ScriptValueNode* messageHead = message->value.node;
        ScriptValueNode* messageArgs = messageHead->next;
        PrintFormatted("Splice assert: ");
        IgnoreScriptArgument(1, &messageArgs->value, scope);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// The script's if form (if condition then [else]): evaluates the condition; only a value whose
// word is 1 (true, or the int 1) takes the then-branch, unlike or, and, cond and while, which take
// anything but boolean false; otherwise the else-branch, or the empty result when there is none.
ScriptValue EvalScriptIf(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* condition;
    ScriptValueNode* thenBranch;
    ScriptValueNode* elseBranch;
    condition = expr->value.node->next;
    thenBranch = condition->next;
    elseBranch = thenBranch->next;
    result = EvalScriptExpression(condition, scope);
    if (result.i == 1) {
        result = EvalScriptExpression(thenBranch, scope);
    } else if (elseBranch != 0) {
        result = EvalScriptExpression(elseBranch, scope);
    } else {
        SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    }
    return result;
}

// The script's or form: evaluates the operands in order and gives back the first one that is not
// boolean false, without evaluating the rest; false when none is.
ScriptValue EvalScriptOr(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* operand = expr->value.node->next;
    if (operand != 0) {
        do {
            result = EvalScriptExpression(operand, scope);
            if (result.tag != SCRIPT_TAG_BOOL || result.i != 0)
                return result;
            operand = operand->next;
        } while (operand != 0);
    }
    SetScriptValueBool(&result, 0);
    return result;
}

// The script's and form: starts from true and evaluates the operands in order, stopping at the
// first boolean false (which it gives back); otherwise it gives back the last operand's value.
ScriptValue EvalScriptAnd(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, 1);
    for (ScriptValueNode* operand = expr->value.node->next; operand != 0; operand = operand->next) {
        result = EvalScriptExpression(operand, scope);
        if (result.tag == SCRIPT_TAG_BOOL && result.i == 0)
            return result;
    }
    return result;
}

// The script's cond form: each clause is a test followed by a body. It runs the body of the first
// clause whose test is not boolean false (an else clause always matches) and gives back the body's
// last value, or the test's own value when the body is empty; no matching clause gives the empty
// result.
ScriptValue EvalScriptCond(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result, test;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    ScriptValueNode* clause = expr->value.node->next;
    while (clause) {
        ScriptValueNode* e = clause->value.node;
        s32 matched;
        if (e->value.tag == SCRIPT_FORM_ELSE) {
            matched = 1;
        } else {
            test = EvalScriptExpression(e, scope);
            matched = 0;
            if (test.tag != SCRIPT_TAG_BOOL || test.i != 0)
                matched = 1;
            if (matched && e->next == 0)
                result = test;
        }
        if (matched) {
            // Run the body; the loop then ends
            for (e = e->next; e; e = e->next) {
                result = EvalScriptExpression(e, scope);
            }
            clause = 0;
        } else {
            clause = clause->next;
        }
    }
    return result;
}

// The script's case form: evaluates the key, then walks the clauses, each a list of constants and a
// body. The first clause that has a constant identical to the key (TestScriptValuesIdentical), or
// the else clause, has its body evaluated and the last value is the result; no match gives the
// empty result.
ScriptValue EvalScriptCase(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue compared[2];    // the key and the constant, as TestScriptValuesIdentical's arguments
    ScriptValue same;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    // The key
    ScriptValueNode* key = expr->value.node->next;
    compared[0] = EvalScriptExpression(key, scope);
    // The first clause holding an identical constant (or the else clause) runs its body
    expr = key->next;
    if (expr) do {
        ScriptValueNode* e = expr->value.node;
        s32 found;
        if (e->value.tag == SCRIPT_FORM_ELSE) {
            found = 1;
        } else {
            found = 0;
            ScriptValueNode* constant = e->value.node;
            if (constant) {
                do {
                    compared[1] = constant->value;
                    same = TestScriptValuesIdentical(2, compared, scope);
                    if (same.tag == SCRIPT_TAG_BOOL && same.i != 0) {
                        found = 1;
                        constant = 0;
                    } else {
                        constant = constant->next;
                    }
                } while (constant);
            }
        }
        if (found) {
            e = e->next;
            if (e) {
                do {
                    result = EvalScriptExpression(e, scope);
                    e = e->next;
                } while (e);
            }
            expr = 0;
        } else {
            expr = expr->next;
        }
    } while (expr);
    return result;
}

// The script's let form: when the first operand is a list of (name value) bindings, evaluates each
// value in the outer scope and defines it in a new scope whose parent is the current one; otherwise
// the body runs in the current scope. The remaining operands are evaluated in order and the last
// value is the result.
ScriptValue EvalScriptLet(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result, value, defined;
    ScriptValueNode* bindings = expr->value.node->next;
    ScriptScope* bodyScope;
    ScriptValueNode* body;
    // The bindings: each value evaluated in the outer scope and defined in the new one
    if (bindings->value.tag == SCRIPT_TAG_LIST) {
        bodyScope = NewScriptScope();
        ScriptValueNode* binding = bindings->value.node;
        if (binding) {
            do {
                ScriptValueNode* name = binding->value.node;
                value = EvalScriptExpression(name->next, scope);
                defined = DefineScriptVariable(bodyScope, name->value.i, &value);
                binding = binding->next;
            } while (binding);
        }
        SetScriptScopeParent(bodyScope, scope);
    } else {
        bodyScope = scope;
    }
    // The body
    body = bindings->next;
    while (body) {
        result = EvalScriptExpression(body, bodyScope);
        body = body->next;
    }
    return result;
}

// The script's while form: evaluates the test and, for as long as it is not boolean false,
// evaluates the body; gives back the empty result.
ScriptValue EvalScriptWhile(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue value;
    ScriptValueNode* test = expr->value.node->next;
    ScriptValueNode* body = test->next;
    for (;;) {
        value = EvalScriptExpression(test, scope);
        if (value.tag == SCRIPT_TAG_BOOL && value.i == 0)
            break;
        value = EvalScriptExpression(body, scope);
    }
    SetScriptValueTag(&value, SCRIPT_TAG_NOTHING);
    return value;
}

// The script's lambda form (lambda (params...) body...): makes a function record holding the
// defining scope, the parameter list, the body and the parameter count; a rest marker ends the
// fixed parameters and says the function takes the rest of the arguments as a list.
ScriptValue EvalScriptLambda(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* params = expr->value.node->next;
    ScriptValueNode* body = params->next;
    ScriptFunctionRecord* function = NewScriptFunctionRecord();
    function->scope = (s32)scope;
    if (params->value.tag == SCRIPT_TAG_EMPTY_LIST)
        function->params = 0;
    else
        function->params = (s32)params->value.node;
    function->body = (s32)body;
    // Count the fixed parameters, up to a rest marker
    s32 takesRest = 0;
    s32 fixedCount = 0;
    ScriptValueNode* param = (ScriptValueNode*)function->params;
    while (param != 0) {
        if (param->value.tag == SCRIPT_FORM_REST) {
            takesRest = 1;
            param = 0;
        } else {
            param = param->next;
            fixedCount++;
        }
    }
    function->paramCount = fixedCount;
    function->takesRest = takesRest;
    SetScriptValueFunction(&result, function);
    return result;
}

// Evaluates a chain of expressions (at least one) in order and gives back the last result: a
// script function's body.
ScriptValue EvalScriptBody(ScriptValueNode* list, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* e = list;
    do {
        result = EvalScriptExpression(e, scope);
        e = e->next;
    } while (e);
    return result;
}

// Evaluator for a sequence (begin e...): evaluates each expression in order and gives back the last
// result (the empty value when there are none).
ScriptValue EvalScriptSequence(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    for (ScriptValueNode* e = expr->value.node->next; e != 0; e = e->next) {
        result = EvalScriptExpression(e, scope);
    }
    return result;
}

// The most arguments a call evaluates (EvalScriptCall's argument array).
#define SCRIPT_CALL_MAX_ARGS 32

// Evaluates a call: the operator is a built-in (an index into g_scriptBuiltins), a host function or
// a script function. The fixed arguments are evaluated into an array and, when the operator takes
// the rest, the extra ones are collected into a list after them. A built-in or host function is
// called directly; a script function's body runs in a new scope under its defining scope. Nothing
// checks the argument count (fewer arguments than the operator takes run off the end of the
// chain) or the operator's tag: an operator of any other tag has its counts read as if it were a
// function record and its arguments evaluated, and nothing is called (the result is the last
// fixed argument's value).
ScriptValue EvalScriptCall(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValueNode* arg;
    ScriptValue op;
    ScriptValue value;
    ScriptValue args[SCRIPT_CALL_MAX_ARGS];
    s32 paramTotal;
    ScriptBuiltin* builtin;
    ScriptHostCall* host;
    ScriptFunctionRecord* function;
    s32 fixedCount;
    s32 takesRest;
    s32 argCount;
    s32 i;

    // The operator: how many fixed arguments it takes and whether it takes the rest
    ScriptValueNode* head = expr->value.node;
    op = EvalScriptExpression(head, scope);
    if (op.tag == SCRIPT_TAG_BUILTIN) {
        builtin = &g_scriptBuiltins[op.i];
        fixedCount = builtin->count;
        takesRest = builtin->rest;
    } else if (op.tag == SCRIPT_TAG_HOST_FUNCTION) {
        host = (ScriptHostCall*)op.p;
        takesRest = 0;
        fixedCount = host->count;
    } else {
        function = op.rec;
        fixedCount = function->paramCount;
        takesRest = function->takesRest;
    }
    // Evaluate the fixed arguments, then gather the others into the rest list
    arg = head->next;
    paramTotal = fixedCount + (takesRest != 0);
    argCount = fixedCount;
    for (i = 0; i < fixedCount; i++) {
        value = EvalScriptExpression(arg, scope);
        args[i] = value;
        arg = arg->next;
    }
    if (takesRest) {
        ScriptValueNode* tail = 0;
        ScriptValueNode* restHead = 0;
        ScriptValueNode* m;
        for (m = arg; m; m = m->next) {
            ScriptValueNode* e = NewScriptValueNode();
            e->value = EvalScriptExpression(m, scope);
            if (tail) {
                tail->next = e;
                tail = e;
            } else {
                tail = e;
                restHead = e;
            }
            argCount++;
        }
        if (restHead) {
            SetScriptValueChain(&args[i], restHead);
        } else {
            SetScriptValueTag(&args[i], SCRIPT_TAG_EMPTY_LIST);
        }
    }
    switch (op.tag) {
    // A built-in
    case SCRIPT_TAG_BUILTIN:
        value = builtin->fn(argCount, args, scope);
        break;
    // A script function: bind each argument to its parameter (skipping the rest marker) in a new
    // scope under its defining one, then run the body there
    case SCRIPT_TAG_FUNCTION: {
        function = op.rec;
        ScriptScope* callScope = NewScriptScope();
        SetScriptScopeParent(callScope, (ScriptScope*)function->scope);
        ScriptValueNode* param = (ScriptValueNode*)function->params;
        for (i = 0; i < paramTotal; i++) {
            ScriptValue bound;
            if (SCRIPT_FORM_REST == param->value.tag) {
                param = param->next;
            }
            bound = DefineScriptVariable(callScope, param->value.i, &args[i]);
            param = param->next;
        }
        value = EvalScriptBody((ScriptValueNode*)function->body, callScope);
        break;
    }
    // A host function
    case SCRIPT_TAG_HOST_FUNCTION:
        value = host->fn(host->self, argCount, args);
        break;
    }
    return value;
}

// The script's import form: takes the entry number written after the operator, finds that script
// entry's scope in the current world (evaluating the entry first if it has not run yet) and adds it
// as another parent of the current scope. Gives back the empty result.
ScriptValue EvalScriptImportScope(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptScope* imported;
    s32 entry;

    entry = expr->value.node->next->value.i;
    imported = GetScriptEntryScope(entry, g_currentWorld);
    if (imported == 0) {
        result = EvalScriptEntry(entry, g_currentWorld);
        imported = GetScriptEntryScope(entry, g_currentWorld);
    }
    AddScriptScopeParent(scope, imported);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// The script evaluator: a constant (int, float, vector, matrix, bool, built-in, function, empty
// list...) evaluates to itself, a variable node is looked up in the scope, and a list is dispatched
// on its head's node kind to the form handlers; quote gives its operand unevaluated. Any other list
// is a call.
ScriptValue EvalScriptExpression(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    switch (expr->value.tag) {
    case SCRIPT_TAG_EMPTY_LIST:
    case SCRIPT_TAG_INT: case SCRIPT_TAG_FLOAT: case SCRIPT_TAG_VECTOR: case SCRIPT_TAG_MATRIX:
    case SCRIPT_TAG_QUADRATIC: case SCRIPT_TAG_FLOAT_PAIR: case SCRIPT_TAG_FLOAT_TRIPLE: case SCRIPT_TAG_BOOL:
    case SCRIPT_TAG_BUILTIN:
    case SCRIPT_TAG_OBJECT: case SCRIPT_TAG_HOST_FUNCTION:
        result = expr->value;
        break;
    // A variable: the reader stores a name as a tag 0x1C node holding its key
    case SCRIPT_TAG_SYMBOL:
        result = EvalScriptVariable(expr, scope);
        break;
    case SCRIPT_TAG_LIST: {
        ScriptValueNode* head = expr->value.node;
        switch (head->value.tag) {
        case SCRIPT_FORM_ASSIGN: result = EvalScriptAssign(expr, scope); break;
        case SCRIPT_FORM_DEFINE: result = EvalScriptDefine(expr, scope); break;
        case SCRIPT_FORM_ASSERT: result = EvalScriptAssert(expr, scope); break;
        case SCRIPT_FORM_IF: result = EvalScriptIf(expr, scope); break;
        case SCRIPT_FORM_OR: result = EvalScriptOr(expr, scope); break;
        case SCRIPT_FORM_AND: result = EvalScriptAnd(expr, scope); break;
        case SCRIPT_FORM_COND: result = EvalScriptCond(expr, scope); break;
        case SCRIPT_FORM_CASE: result = EvalScriptCase(expr, scope); break;
        case SCRIPT_FORM_LET: result = EvalScriptLet(expr, scope); break;
        case SCRIPT_FORM_WHILE: result = EvalScriptWhile(expr, scope); break;
        case SCRIPT_FORM_SEQUENCE: result = EvalScriptSequence(expr, scope); break;
        case SCRIPT_FORM_LAMBDA: result = EvalScriptLambda(expr, scope); break;
        case SCRIPT_FORM_QUOTE: result = head->next->value; break;
        case SCRIPT_FORM_IMPORT: result = EvalScriptImportScope(expr, scope); break;
        default: result = EvalScriptCall(expr, scope); break;
        }
        break;
    }
    }
    return result;
}

// Makes parent the scope's only enclosing scope.
void SetScriptScopeParent(ScriptScope* scope, ScriptScope* parent)
{
    scope->parents[0] = parent;
    scope->count = 1;
}

// Appends parent to the scope's list of enclosing scopes.
void AddScriptScopeParent(ScriptScope* scope, ScriptScope* parent)
{
    scope->parents[scope->count++] = parent;
}

// Adds a new variable (key, a copy of value) to the front of the scope's chain and gives back the
// empty value.
ScriptValue DefineScriptVariable(ScriptScope* scope, s32 key, ScriptValue* value)
{
    ScriptValue result;
    KeyedScriptValue* variable;

    variable = NewKeyedValue();
    variable->key = key;
    variable->value = *value;
    variable->next = scope->head;
    scope->head = variable;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Stores value into the variable of that key found in the scope chain (nothing if there is none)
// and gives back the empty value.
ScriptValue AssignScriptVariable(ScriptScope* scope, s32 key, ScriptValue* value)
{
    ScriptValue result;
    ScriptValue* variable;

    variable = FindScriptVariable(scope, key, 1);
    if (variable != 0) {
        *variable = *value;
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Finds the variable of that key (in the parent scopes too when searchParents is set); copies its
// value into out (when out is not null) and gives back 1, or gives back 0 when there is none.
s32 LookupScriptVariable(ScriptScope* scope, s32 key, s32 searchParents, ScriptValue* out)
{
    ScriptValue* variable = FindScriptVariable(scope, key, searchParents);
    if (variable != 0) {
        if (out)
            *out = *variable;
        return 1;
    }
    return 0;
}

// The value stored under key in scope's own variables, or 0. With searchParents set it also
// searches the parent scopes (depth first), the scope's busy flag keeping a cycle of scopes from
// being searched twice.
ScriptValue* FindScriptVariable(ScriptScope* scope, s32 key, s32 searchParents)
{
    ScriptValue* found = 0;
    KeyedScriptValue* variable;
    s32 i;

    scope->busy = 1;
    for (variable = scope->head; variable != 0; variable = variable->next) {
        if (variable->key == key) {
            found = &variable->value;
            goto done;
        }
    }
    if (searchParents != 0) {
        for (i = 0; i < scope->count; i++) {
            ScriptScope* parent = scope->parents[i];
            if (parent->busy == 0) {
                found = FindScriptVariable(parent, key, searchParents);
                if (found != 0)
                    goto done;
            }
        }
    }
done:
    scope->busy = 0;
    return found;
}

// Copies a scope into dst: its parent list and a copy of its variables.
void CopyScriptScope(ScriptScope* src, ScriptScope* dst)
{
    dst->count = src->count;
    CopyMemory(dst->parents, src->parents, src->count * sizeof(ScriptScope*));
    if (src->head != 0) {
        KeyedScriptValue* copy = NewKeyedValue();
        CopyKeyedValueChain(src->head, copy, (s32)dst);
        dst->head = copy;
    }
}

// Takes a scope from the pool and clears it.
ScriptScope* NewScriptScope(void)
{
    ScriptScope* scope = (ScriptScope*)TakePoolEntry(&g_scopePool);
    FillMemory(scope, 0, sizeof(ScriptScope));
    return scope;
}

// The scope pool's remove callback (installed by value.cpp); it does nothing.
void ReleaseScriptScope(void)
{
}

// The collector's stacks (the global g_markStacks) need no setup: an empty constructor.
MarkStacks::MarkStacks()
{
}

// And an empty destructor.
MarkStacks::~MarkStacks()
{
}

// Empties the collector's root array and root-list array.
void ResetMarkRoots(MarkStacks* self)
{
    self->rootCount = 0;
    self->listCount = 0;
}

// Called when the script machine shuts down; does nothing.
void ShutDownMarkRoots(MarkStacks* self) {}

// Adds value to the collector's root array unless it is already there.
void AddUniqueMarkRoot(MarkStacks* self, MarkEntry* value)
{
    for (int i = 0; i < self->rootCount; i++)
        if (self->roots[i] == value)
            return;
    self->roots[self->rootCount++] = value;
}

// Adds a keyed-value list to the collector's root lists.
void AddMarkRootList(MarkStacks* self, KeyedScriptValueList* list) { self->lists[self->listCount++] = list; }

// Pushes an entry on the collector's object (scope) stack.
void PushMarkObject(MarkStacks* self, MarkEntry* value) { self->objects[self->objectCount++] = value; }

// Pops the top of the collector's object stack, or gives back null when it is empty.
MarkEntry* PopMarkObject(MarkStacks* self)
{
    if (self->objectCount > 0)
        return self->objects[--self->objectCount];
    return 0;
}

// Pushes an entry on the collector's value-chain stack.
void PushMarkChain(MarkStacks* self, MarkEntry* value) { self->chains[self->chainCount++] = value; }

// Pops the top of the collector's chain stack, or gives back null when it is empty.
MarkEntry* PopMarkChain(MarkStacks* self)
{
    if (self->chainCount > 0)
        return self->chains[--self->chainCount];
    return 0;
}

// Pushes a function record on the collector's record stack.
void PushMarkRecord(MarkStacks* self, MarkRecord* value) { self->records[self->recordCount++] = value; }

// Pops the top of the collector's record stack, or gives back null when it is empty.
MarkRecord* PopMarkRecord(MarkStacks* self)
{
    if (self->recordCount > 0)
        return self->records[--self->recordCount];
    return 0;
}

// Records the current live end of each of the five script pools (value nodes, scopes, keyed
// values, payloads, property references); a scope copy (base_object.cpp) calls it before it
// allocates.
void MarkPoolLiveEnds(MarkStacks* self)
{
    MarkPoolLiveEnd(&g_valueNodePool);
    MarkPoolLiveEnd(&g_scopePool);
    MarkPoolLiveEnd(&g_keyedValuePool);
    MarkPoolLiveEnd(&g_functionRecordPool);
    MarkPoolLiveEnd(&g_hostCallPool);
}

// The mark phase of the script pool collector: pops entries off the object, record and chain mark
// stacks until all are empty and marks (MarkPoolEntryUsed) everything they reach, pushing each
// newly marked scope, value chain or function record on the matching stack so it is walked in turn.
// The three tag switches are written out in full.
void DrainMarkStacks(MarkStacks* self)
{
    MarkEntry* entry;
    MarkEntry* held;
    MarkEntry* scope;
    for (;;) {
        // A scope: its variables and what they hold, then its parent scopes
        scope = PopMarkObject(self);
        if (scope) {
            MarkEntry* variable = scope->keyedChain;
            if (variable) {
                do {
                    MarkPoolEntryUsed(variable);
                    MarkEntry* value = (MarkEntry*)&variable->payload;
                    switch (value->tag) {
                    case SCRIPT_TAG_LIST:
                        entry = value->payload;
                        if (IsPoolEntryUnmarked(entry)) {
                            MarkPoolEntryUsed(entry);
                            PushMarkChain(self, entry);
                        }
                        break;
                    case SCRIPT_TAG_FUNCTION:
                        held = value->payload;
                        if (IsPoolEntryUnmarked(held)) {
                            MarkPoolEntryUsed(held);
                            PushMarkRecord(self, (MarkRecord*)held);
                        }
                        break;
                    case SCRIPT_TAG_HOST_FUNCTION:
                        MarkPoolEntryUsed(value->payload);
                        break;
                    }
                    variable = variable->nextKeyed;
                } while (variable);
            }
            // A scope's tag word is its parent count, and its parents start at the payload word
            if (scope->tag > 0) {
                s32 i = 0;
                MarkEntry** parent = &scope->payload;
                do {
                    entry = *parent;
                    if (IsPoolEntryUnmarked(entry)) {
                        MarkPoolEntryUsed(entry);
                        PushMarkObject(self, entry);
                    }
                    i++;
                    parent++;
                } while (i < scope->tag);
            }
            continue;
        }
        // A function record: its parameter nodes, its body and its defining scope
        MarkRecord* record = PopMarkRecord(self);
        if (record) {
            entry = record->nodes;
            if (entry) {
                do {
                    MarkPoolEntryUsed(entry);
                    entry = entry->next;
                } while (entry);
            }
            entry = record->body;
            if (IsPoolEntryUnmarked(entry)) {
                MarkPoolEntryUsed(entry);
                PushMarkChain(self, entry);
            }
            scope = record->scope;
            if (IsPoolEntryUnmarked(scope)) {
                MarkPoolEntryUsed(scope);
                PushMarkObject(self, scope);
            }
            continue;
        }
        // A value chain: what the head holds, then the rest of the chain
        entry = PopMarkChain(self);
        if (!entry)
            return;
        switch (entry->tag) {
        case SCRIPT_TAG_LIST:
            held = entry->payload;
            if (IsPoolEntryUnmarked(held)) {
                MarkPoolEntryUsed(held);
                PushMarkChain(self, held);
            }
            break;
        case SCRIPT_TAG_FUNCTION:
            held = entry->payload;
            if (IsPoolEntryUnmarked(held)) {
                MarkPoolEntryUsed(held);
                PushMarkRecord(self, (MarkRecord*)held);
            }
            break;
        case SCRIPT_TAG_HOST_FUNCTION:
            MarkPoolEntryUsed(entry->payload);
            break;
        }
        entry = entry->next;
        if (entry) {
            if (IsPoolEntryUnmarked(entry)) {
                MarkPoolEntryUsed(entry);
                PushMarkChain(self, entry);
            }
        }
    }
}

// The garbage collector of the script machine's pools: clears the live marks of the five pools,
// marks and walks everything reachable from the registered roots, the root lists, and the queued
// script event handlers of the current world (DrainMarkStacks), then releases every pool entry left
// unmarked.
void CollectScriptPools(MarkStacks* self)
{
    // Clear every mark, then mark the roots, the values of the root lists and the event handlers
    // queued in the current world
    ClearPoolLiveStates(&g_valueNodePool);
    ClearPoolLiveStates(&g_scopePool);
    ClearPoolLiveStates(&g_keyedValuePool);
    ClearPoolLiveStates(&g_functionRecordPool);
    ClearPoolLiveStates(&g_hostCallPool);
    s32 i = self->rootCount;
    self->objectCount = 0;
    self->chainCount = 0;
    self->recordCount = 0;
    for (i--; i >= 0; i--) {
        MarkEntry* root = self->roots[i];
        if (IsPoolEntryUnmarked(root)) {
            MarkPoolEntryUsed(root);
            PushMarkObject(self, root);
        }
    }
    s32 j = self->listCount;
    for (j--; j >= 0; j--) {
        for (KeyedScriptValue* variable = self->lists[j]->head; variable; variable = variable->next) {
            MarkPoolEntryUsed((MarkEntry*)variable);
            ScriptValue* value = &variable->value;
            switch (value->tag) {
            case SCRIPT_TAG_LIST: {
                MarkEntry* chain = (MarkEntry*)value->p;
                if (IsPoolEntryUnmarked(chain)) {
                    MarkPoolEntryUsed(chain);
                    PushMarkChain(self, chain);
                }
                break;
            }
            case SCRIPT_TAG_FUNCTION: {
                MarkEntry* record = (MarkEntry*)value->p;
                if (IsPoolEntryUnmarked(record)) {
                    MarkPoolEntryUsed(record);
                    PushMarkRecord(self, (MarkRecord*)record);
                }
                break;
            }
            case SCRIPT_TAG_HOST_FUNCTION:
                MarkPoolEntryUsed((MarkEntry*)value->p);
                break;
            }
        }
    }
    for (QueuedCall* call = (QueuedCall*)g_currentWorld->queuedCallHead; call; call = call->next) {
        if ((void*)call->fn == (void*)RunScriptEventHandler) {
            MarkEntry* handlerArgs = (MarkEntry*)call->eventArg;
            if (handlerArgs && IsPoolEntryUnmarked(handlerArgs)) {
                MarkPoolEntryUsed(handlerArgs);
                PushMarkChain(self, handlerArgs);
            }
        }
    }
    // Walk everything they reach, then free what was not marked
    DrainMarkStacks(self);
    ReleaseDeadPoolEntries(&g_valueNodePool);
    ReleaseDeadPoolEntries(&g_scopePool);
    ReleaseDeadPoolEntries(&g_keyedValuePool);
    ReleaseDeadPoolEntries(&g_functionRecordPool);
    ReleaseDeadPoolEntries(&g_hostCallPool);
}
