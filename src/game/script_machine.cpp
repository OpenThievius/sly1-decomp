// SPDX-License-Identifier: CC0-1.0
// The script machine's evaluator, scopes and collector: the special forms EvalScriptVariable to
// EvalScriptImport and EvalScriptExpression, which dispatches to them by the expression's
// kind; the scope chain (SetScriptScopeParent to DestroyScriptScope); the collector's roots and
// mark stacks (g_scriptCollector) with CollectScriptGarbage; and the static initializer, which constructs
// g_scriptCollector. The evaluator and its handlers take an expression (a chain of ScriptCell) and
// the scope, and return the value; the built-ins EvalScriptCall calls are in script_builtins.cpp.
#include "common.h"
#include "mark_stacks.h"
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
#include "functions/memory_set.h"
#include "functions/script_machine.h"
#include "functions/value.h"
#include "functions/world.h"

ScriptCollector g_scriptCollector;

// Evaluator for a variable node (its int is the variable's key): looks the key up through the
// scope chain and gives back its value.
ScriptValue EvalScriptVariable(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue value;
    LookupScriptVariable(scope, expr->value.i, 1, &value);
    return value;
}

// Evaluator for an assignment (set! name value): evaluates the value, stores it into the existing
// variable of that key in the scope chain (AssignScriptVariable) and gives back what that gives.
ScriptValue EvalScriptAssign(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* op = expr->value.node;
    ScriptCell* name = op->next;
    result = EvalScriptExpression(name->next, scope);
    result = AssignScriptVariable(scope, name->value.i, &result);
    return result;
}

// Evaluator for a definition (define name value): evaluates the value and defines a new variable
// of that key in the innermost scope (DefineScriptVariable), giving back what that gives.
ScriptValue EvalScriptDefine(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* op = expr->value.node;
    ScriptCell* name = op->next;
    result = EvalScriptExpression(name->next, scope);
    result = DefineScriptVariable(scope, name->value.i, &result);
    return result;
}

// The script's assert form (assert condition (message...)): evaluates the condition and, when its
// word is zero, prints "Splice assert: " (PrintFormatted) and hands the message's first argument,
// unevaluated, to PrintScriptValue, which drops it. Either way it gives back the empty result.
ScriptValue EvalScriptAssert(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* op = expr->value.node;
    ScriptCell* condition = op->next;
    ScriptCell* message = condition->next;
    result = EvalScriptExpression(condition, scope);
    if (result.i == 0) {
        ScriptCell* messageHead = message->value.node;
        ScriptCell* messageArgs = messageHead->next;
        PrintFormatted("Splice assert: ");
        PrintScriptValue(1, &messageArgs->value, scope);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// The script's if form (if condition then [else]): evaluates the condition; only a value whose
// word is 1 (true, or the int 1) takes the then-branch, unlike or, and, cond and while, which take
// anything but boolean false; otherwise the else-branch, or the empty result when there is none.
ScriptValue EvalScriptIf(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* condition = expr->value.node->next;
    ScriptCell* thenBranch = condition->next;
    ScriptCell* elseBranch = thenBranch->next;
    result = EvalScriptExpression(condition, scope);
    if (result.i == 1) {
        result = EvalScriptExpression(thenBranch, scope);
    } else if (elseBranch) {
        result = EvalScriptExpression(elseBranch, scope);
    } else {
        SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    }
    return result;
}

// The script's or form: evaluates the operands in order and gives back the first one that is not
// boolean false, without evaluating the rest; false when none is.
ScriptValue EvalScriptOr(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* operand = expr->value.node->next;
    while (operand) {
        result = EvalScriptExpression(operand, scope);
        if (result.tag != SCRIPT_TAG_BOOL || result.i != 0)
            return result;
        operand = operand->next;
    }
    SetScriptValueBool(&result, 0);
    return result;
}

// The script's and form: starts from true and evaluates the operands in order, stopping at the
// first boolean false (which it gives back); otherwise it gives back the last operand's value.
ScriptValue EvalScriptAnd(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, 1);
    for (ScriptCell* operand = expr->value.node->next; operand; operand = operand->next) {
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
ScriptValue EvalScriptCond(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result, test;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    ScriptCell* clause = expr->value.node->next;
    while (clause) {
        ScriptCell* e = clause->value.node;
        s32 matched;
        if (e->value.tag == SCRIPT_FORM_ELSE) {
            matched = 1;
        } else {
            test = EvalScriptExpression(e, scope);
            matched = 0;
            if (test.tag != SCRIPT_TAG_BOOL || test.i != 0)
                matched = 1;
            if (matched && !e->next)
                result = test;
        }
        if (matched) {
            // Run the body; the loop then ends
            for (e = e->next; e; e = e->next) {
                result = EvalScriptExpression(e, scope);
            }
            clause = NULL;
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
ScriptValue EvalScriptCase(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue compared[2];    // the key and the constant, as TestScriptValuesIdentical's arguments
    ScriptValue same;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    // The key
    ScriptCell* key = expr->value.node->next;
    compared[0] = EvalScriptExpression(key, scope);
    // The first clause holding an identical constant (or the else clause) runs its body
    expr = key->next;
    if (expr) do {
        ScriptCell* e = expr->value.node;
        s32 found;
        if (e->value.tag == SCRIPT_FORM_ELSE) {
            found = 1;
        } else {
            found = 0;
            ScriptCell* constant = e->value.node;
            while (constant) {
                compared[1] = constant->value;
                same = TestScriptValuesIdentical(2, compared, scope);
                if (same.tag == SCRIPT_TAG_BOOL && same.i != 0) {
                    found = 1;
                    constant = NULL;
                } else {
                    constant = constant->next;
                }
            }
        }
        if (found) {
            e = e->next;
            while (e) {
                result = EvalScriptExpression(e, scope);
                e = e->next;
            }
            expr = NULL;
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
ScriptValue EvalScriptLet(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result, value, defined;
    ScriptCell* bindings = expr->value.node->next;
    ScriptScope* bodyScope;
    // The bindings: each value evaluated in the outer scope and defined in the new one
    if (bindings->value.tag == SCRIPT_TAG_LIST) {
        bodyScope = NewScriptScope();
        ScriptCell* binding = bindings->value.node;
        while (binding) {
            ScriptCell* name = binding->value.node;
            value = EvalScriptExpression(name->next, scope);
            defined = DefineScriptVariable(bodyScope, name->value.i, &value);
            binding = binding->next;
        }
        SetScriptScopeParent(bodyScope, scope);
    } else {
        bodyScope = scope;
    }
    // The body
    ScriptCell* body = bindings->next;
    while (body) {
        result = EvalScriptExpression(body, bodyScope);
        body = body->next;
    }
    return result;
}

// The script's while form: evaluates the test and, for as long as it is not boolean false,
// evaluates the body; gives back the empty result.
ScriptValue EvalScriptWhile(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue value;
    ScriptCell* test = expr->value.node->next;
    ScriptCell* body = test->next;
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
ScriptValue EvalScriptLambda(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* params = expr->value.node->next;
    ScriptCell* body = params->next;
    ScriptClosure* function = NewScriptClosure();
    function->scope = scope;
    if (params->value.tag == SCRIPT_TAG_EMPTY_LIST)
        function->params = NULL;
    else
        function->params = params->value.node;
    function->body = body;
    // Count the fixed parameters, up to a rest marker
    s32 takesRest = 0;
    s32 fixedCount = 0;
    ScriptCell* param = function->params;
    while (param) {
        if (param->value.tag == SCRIPT_FORM_REST) {
            takesRest = 1;
            param = NULL;
        } else {
            param = param->next;
            fixedCount++;
        }
    }
    function->paramCount = fixedCount;
    function->takesRest = takesRest;
    SetScriptValueClosure(&result, function);
    return result;
}

// Evaluates a chain of expressions (at least one) in order and gives back the last result: a
// script function's body.
ScriptValue EvalScriptBody(ScriptCell* list, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* e = list;
    do {
        result = EvalScriptExpression(e, scope);
        e = e->next;
    } while (e);
    return result;
}

// Evaluator for a sequence (begin e...): evaluates each expression in order and gives back the last
// result (the empty value when there are none).
ScriptValue EvalScriptSequence(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    for (ScriptCell* e = expr->value.node->next; e; e = e->next) {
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
ScriptValue EvalScriptCall(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue op;
    ScriptValue value;
    ScriptValue args[SCRIPT_CALL_MAX_ARGS];
    s32 paramTotal;
    ScriptBuiltin* builtin;
    ScriptBoundMethod* host;
    ScriptClosure* function;
    s32 fixedCount;
    s32 takesRest;
    s32 i;

    // The operator: how many fixed arguments it takes and whether it takes the rest
    ScriptCell* head = expr->value.node;
    op = EvalScriptExpression(head, scope);
    if (op.tag == SCRIPT_TAG_BUILTIN) {
        builtin = &g_scriptBuiltins[op.i];
        fixedCount = builtin->count;
        takesRest = builtin->rest;
    } else if (op.tag == SCRIPT_TAG_METHOD) {
        host = op.host;
        takesRest = 0;
        fixedCount = host->count;
    } else {
        function = op.rec;
        fixedCount = function->paramCount;
        takesRest = function->takesRest;
    }
    // Evaluate the fixed arguments, then gather the others into the rest list
    ScriptCell* arg = head->next;
    paramTotal = fixedCount + (takesRest != 0);
    s32 argCount = fixedCount;
    for (i = 0; i < fixedCount; i++) {
        value = EvalScriptExpression(arg, scope);
        args[i] = value;
        arg = arg->next;
    }
    if (takesRest) {
        ScriptCell* tail = NULL;
        ScriptCell* restHead = NULL;
        ScriptCell* m;
        for (m = arg; m; m = m->next) {
            ScriptCell* e = NewScriptCell();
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
            SetScriptValueList(&args[i], restHead);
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
    case SCRIPT_TAG_CLOSURE: {
        function = op.rec;
        ScriptScope* callScope = NewScriptScope();
        SetScriptScopeParent(callScope, function->scope);
        ScriptCell* param = function->params;
        for (i = 0; i < paramTotal; i++) {
            ScriptValue bound;
            if (param->value.tag == SCRIPT_FORM_REST) {
                param = param->next;
            }
            bound = DefineScriptVariable(callScope, param->value.i, &args[i]);
            param = param->next;
        }
        value = EvalScriptBody(function->body, callScope);
        break;
    }
    // A host function
    case SCRIPT_TAG_METHOD:
        value = host->fn(host->self, argCount, args);
        break;
    }
    return value;
}

// The script's import form: takes the entry number written after the operator, finds that script
// entry's scope in the current world (evaluating the entry first if it has not run yet) and adds it
// as another parent of the current scope. Gives back the empty result.
ScriptValue EvalScriptImport(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;

    s32 entry = expr->value.node->next->value.i;
    ScriptScope* imported = GetScriptEntryScope(entry, g_currentWorld);
    if (!imported) {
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
ScriptValue EvalScriptExpression(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    switch (expr->value.tag) {
    case SCRIPT_TAG_EMPTY_LIST:
    case SCRIPT_TAG_INT: case SCRIPT_TAG_FLOAT: case SCRIPT_TAG_VECTOR: case SCRIPT_TAG_MATRIX:
    case SCRIPT_TAG_QUADRATIC: case SCRIPT_TAG_FLOAT_PAIR: case SCRIPT_TAG_FLOAT_TRIPLE: case SCRIPT_TAG_BOOL:
    case SCRIPT_TAG_BUILTIN:
    case SCRIPT_TAG_OBJECT: case SCRIPT_TAG_METHOD:
        result = expr->value;
        break;
    // A variable: the reader stores a name as a tag 0x1C node holding its key
    case SCRIPT_TAG_SYMBOL:
        result = EvalScriptVariable(expr, scope);
        break;
    case SCRIPT_TAG_LIST: {
        ScriptCell* head = expr->value.node;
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
        case SCRIPT_FORM_IMPORT: result = EvalScriptImport(expr, scope); break;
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

    ScriptBinding* variable = NewScriptBinding();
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

    ScriptValue* variable = FindScriptVariable(scope, key, 1);
    if (variable) {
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
    if (variable) {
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
    ScriptValue* found = NULL;
    ScriptBinding* variable;

    scope->busy = 1;
    for (variable = scope->head; variable; variable = variable->next) {
        if (variable->key == key) {
            found = &variable->value;
            goto done;
        }
    }
    if (searchParents != 0) {
        for (s32 i = 0; i < scope->count; i++) {
            ScriptScope* parent = scope->parents[i];
            if (parent->busy == 0) {
                found = FindScriptVariable(parent, key, searchParents);
                if (found)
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
    if (src->head) {
        ScriptBinding* copy = NewScriptBinding();
        CopyScriptBindings(src->head, copy, dst);
        dst->head = copy;
    }
}

// Takes a scope from the pool and clears it.
ScriptScope* NewScriptScope(void)
{
    ScriptScope* scope = (ScriptScope*)PopZeroedPoolEntry(&g_scriptScopePool);
    FillMemory(scope, 0, sizeof(ScriptScope));
    return scope;
}

// The scope pool's remove callback (installed by value.cpp); it does nothing.
void DestroyScriptScope(ScriptScope* scope)
{
}

// The collector's stacks (the global g_scriptCollector) need no setup: an empty constructor.
ScriptCollector::ScriptCollector()
{
}

// And an empty destructor.
ScriptCollector::~ScriptCollector()
{
}

// Empties the collector's root array and root-list array.
void InitScriptCollector(ScriptCollector* self)
{
    self->rootCount = 0;
    self->listCount = 0;
}

// Called when the script machine shuts down; does nothing.
void ShutDownScriptCollector(ScriptCollector* self) {}

// Adds value to the collector's root array unless it is already there.
void AddScriptRootScope(ScriptCollector* self, MarkEntry* value)
{
    for (int i = 0; i < self->rootCount; i++)
        if (self->roots[i] == value)
            return;
    self->roots[self->rootCount++] = value;
}

// Adds a keyed-value list to the collector's root lists.
void AddScriptRootList(ScriptCollector* self, ScriptBindingList* list) { self->lists[self->listCount++] = list; }

// Pushes an entry on the collector's object (scope) stack.
void PushMarkedScope(ScriptCollector* self, MarkEntry* value) { self->objects[self->objectCount++] = value; }

// Pops the top of the collector's object stack, or gives back null when it is empty.
MarkEntry* PopMarkedScope(ScriptCollector* self)
{
    if (self->objectCount > 0)
        return self->objects[--self->objectCount];
    return NULL;
}

// Pushes an entry on the collector's value-chain stack.
void PushMarkedList(ScriptCollector* self, MarkEntry* value) { self->chains[self->chainCount++] = value; }

// Pops the top of the collector's chain stack, or gives back null when it is empty.
MarkEntry* PopMarkedList(ScriptCollector* self)
{
    if (self->chainCount > 0)
        return self->chains[--self->chainCount];
    return NULL;
}

// Pushes a function record on the collector's record stack.
void PushMarkedClosure(ScriptCollector* self, MarkRecord* value) { self->records[self->recordCount++] = value; }

// Pops the top of the collector's record stack, or gives back null when it is empty.
MarkRecord* PopMarkedClosure(ScriptCollector* self)
{
    if (self->recordCount > 0)
        return self->records[--self->recordCount];
    return NULL;
}

// Records the current live end of each of the five script pools (value nodes, scopes, keyed
// values, payloads, property references); a scope copy (base_object.cpp) calls it before it
// allocates.
void SetScriptSweepStart(ScriptCollector* self)
{
    SetPoolSweepStart(&g_scriptCellPool);
    SetPoolSweepStart(&g_scriptScopePool);
    SetPoolSweepStart(&g_scriptBindingPool);
    SetPoolSweepStart(&g_scriptClosurePool);
    SetPoolSweepStart(&g_scriptMethodPool);
}

// The mark phase of the script pool collector: pops entries off the object, record and chain mark
// stacks until all are empty and marks (MarkPoolEntry) everything they reach, pushing each
// newly marked scope, value chain or function record on the matching stack so it is walked in turn.
void MarkReachableScriptValues(ScriptCollector* self)
{
    MarkEntry* entry;
    MarkEntry* held;
    MarkEntry* scope;
    for (;;) {
        // A scope: its variables and what they hold, then its parent scopes
        scope = PopMarkedScope(self);
        if (scope) {
            MarkEntry* variable = scope->keyedChain;
            while (variable) {
                MarkPoolEntry(variable);
                MarkEntry* value = (MarkEntry*)&variable->payload;
                switch (value->tag) {
                case SCRIPT_TAG_LIST:
                    entry = value->payload;
                    if (IsPoolEntryUnmarked(entry)) {
                        MarkPoolEntry(entry);
                        PushMarkedList(self, entry);
                    }
                    break;
                case SCRIPT_TAG_CLOSURE:
                    held = value->payload;
                    if (IsPoolEntryUnmarked(held)) {
                        MarkPoolEntry(held);
                        PushMarkedClosure(self, (MarkRecord*)held);
                    }
                    break;
                case SCRIPT_TAG_METHOD:
                    MarkPoolEntry(value->payload);
                    break;
                }
                variable = variable->nextKeyed;
            }
            // A scope's tag word is its parent count, and its parents start at the payload word
            if (scope->tag > 0) {
                s32 i = 0;
                MarkEntry** parent = &scope->payload;
                do {
                    entry = *parent;
                    if (IsPoolEntryUnmarked(entry)) {
                        MarkPoolEntry(entry);
                        PushMarkedScope(self, entry);
                    }
                    i++;
                    parent++;
                } while (i < scope->tag);
            }
            continue;
        }
        // A function record: its parameter nodes, its body and its defining scope
        MarkRecord* record = PopMarkedClosure(self);
        if (record) {
            entry = record->nodes;
            while (entry) {
                MarkPoolEntry(entry);
                entry = entry->next;
            }
            entry = record->body;
            if (IsPoolEntryUnmarked(entry)) {
                MarkPoolEntry(entry);
                PushMarkedList(self, entry);
            }
            scope = record->scope;
            if (IsPoolEntryUnmarked(scope)) {
                MarkPoolEntry(scope);
                PushMarkedScope(self, scope);
            }
            continue;
        }
        // A value chain: what the head holds, then the rest of the chain
        entry = PopMarkedList(self);
        if (!entry)
            return;
        switch (entry->tag) {
        case SCRIPT_TAG_LIST:
            held = entry->payload;
            if (IsPoolEntryUnmarked(held)) {
                MarkPoolEntry(held);
                PushMarkedList(self, held);
            }
            break;
        case SCRIPT_TAG_CLOSURE:
            held = entry->payload;
            if (IsPoolEntryUnmarked(held)) {
                MarkPoolEntry(held);
                PushMarkedClosure(self, (MarkRecord*)held);
            }
            break;
        case SCRIPT_TAG_METHOD:
            MarkPoolEntry(entry->payload);
            break;
        }
        entry = entry->next;
        if (entry && IsPoolEntryUnmarked(entry)) {
            MarkPoolEntry(entry);
            PushMarkedList(self, entry);
        }
    }
}

// The garbage collector of the script machine's pools: clears the live marks of the five pools,
// marks and walks everything reachable from the registered roots, the root lists, and the queued
// script event handlers of the current world (MarkReachableScriptValues), then releases every pool entry left
// unmarked.
void CollectScriptGarbage(ScriptCollector* self)
{
    // Clear every mark, then mark the roots, the values of the root lists and the event handlers
    // queued in the current world
    ClearPoolMarks(&g_scriptCellPool);
    ClearPoolMarks(&g_scriptScopePool);
    ClearPoolMarks(&g_scriptBindingPool);
    ClearPoolMarks(&g_scriptClosurePool);
    ClearPoolMarks(&g_scriptMethodPool);
    s32 i = self->rootCount;
    self->objectCount = 0;
    self->chainCount = 0;
    self->recordCount = 0;
    for (i--; i >= 0; i--) {
        MarkEntry* root = self->roots[i];
        if (IsPoolEntryUnmarked(root)) {
            MarkPoolEntry(root);
            PushMarkedScope(self, root);
        }
    }
    s32 j = self->listCount;
    for (j--; j >= 0; j--) {
        for (ScriptBinding* variable = self->lists[j]->head; variable; variable = variable->next) {
            MarkPoolEntry((MarkEntry*)variable);
            ScriptValue* value = &variable->value;
            switch (value->tag) {
            case SCRIPT_TAG_LIST: {
                MarkEntry* chain = value->entry;
                if (IsPoolEntryUnmarked(chain)) {
                    MarkPoolEntry(chain);
                    PushMarkedList(self, chain);
                }
                break;
            }
            case SCRIPT_TAG_CLOSURE: {
                MarkEntry* record = value->entry;
                if (IsPoolEntryUnmarked(record)) {
                    MarkPoolEntry(record);
                    PushMarkedClosure(self, (MarkRecord*)record);
                }
                break;
            }
            case SCRIPT_TAG_METHOD:
                MarkPoolEntry(value->entry);
                break;
            }
        }
    }
    for (QueuedCall* call = g_currentWorld->queuedCallHead; call; call = call->next) {
        if ((void*)call->fn == (void*)RunScriptEventHandler) {
            MarkEntry* handlerArgs = (MarkEntry*)call->eventArg;
            if (handlerArgs && IsPoolEntryUnmarked(handlerArgs)) {
                MarkPoolEntry(handlerArgs);
                PushMarkedList(self, handlerArgs);
            }
        }
    }
    // Walk everything they reach, then free what was not marked
    MarkReachableScriptValues(self);
    SweepPool(&g_scriptCellPool);
    SweepPool(&g_scriptScopePool);
    SweepPool(&g_scriptBindingPool);
    SweepPool(&g_scriptClosurePool);
    SweepPool(&g_scriptMethodPool);
}
