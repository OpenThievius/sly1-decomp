// SPDX-License-Identifier: CC0-1.0
// The script machine: the evaluator of the script language, the scopes that hold a script's
// variables, and the garbage collector of the pools its values live in.
//
// The evaluator walks the lists the level stores (ReadScriptList). A constant is its own value, a
// symbol is the variable of that name, and a list is a special form when its first item is an
// operator (ScriptFormKind) and otherwise a call. Each special form has an evaluator below, which
// takes the whole form and the scope it is evaluated in. Only the bool false is false for or, and,
// cond, case and while.
#include "common.h"
#include "script_collector.h"
#include "world.h"
#include "script_value.h"
#include "script_builtin.h"
#include "queued_call.h"
#include "functions/base_object.h"
#include "functions/heap.h"
#include "functions/object_properties.h"
#include "functions/text_format.h"
#include "functions/script_memory.h"
#include "functions/script_builtins.h"
#include "functions/memory_set.h"
#include "functions/script_machine.h"
#include "functions/script_value.h"
#include "functions/world.h"

// The most arguments a call may have, a rest list counting as one.
#define SCRIPT_CALL_MAX_ARGS 32

ScriptCollector g_scriptCollector;

// A symbol: returns the value of the variable it names, or an unset value when there is none.
ScriptValue EvalScriptVariable(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue value;
    LookupScriptVariable(scope, expr->value.i, 1, &value);
    return value;
}

// (set! name value): changes the variable, wherever in the scope chain it was defined.
ScriptValue EvalScriptAssign(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* name = expr->value.list->next;
    result = EvalScriptExpression(name->next, scope);
    result = AssignScriptVariable(scope, name->value.i, &result);
    return result;
}

// (define name value): defines a variable in the current scope.
ScriptValue EvalScriptDefine(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* name = expr->value.list->next;
    result = EvalScriptExpression(name->next, scope);
    result = DefineScriptVariable(scope, name->value.i, &result);
    return result;
}

// (assert condition (quote message)): reports the message when the condition is false.
ScriptValue EvalScriptAssert(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* condition = expr->value.list->next;
    ScriptCell* quotedMessage = condition->next;
    result = EvalScriptExpression(condition, scope);
    if (result.i == 0) {
        ScriptCell* message = quotedMessage->value.list->next;
        PrintFormatted("Splice assert: ");
        PrintScriptValue(1, &message->value, scope);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// (if condition then [else]). Unlike the other forms it takes only a true bool, or the int 1, for
// true.
ScriptValue EvalScriptIf(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* condition = expr->value.list->next;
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

// (or operand...): the first operand that is not false; the ones after it are not evaluated.
ScriptValue EvalScriptOr(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    for (ScriptCell* operand = expr->value.list->next; operand; operand = operand->next) {
        result = EvalScriptExpression(operand, scope);
        if (result.tag != SCRIPT_TAG_BOOL || result.i != 0) {
            return result;
        }
    }
    SetScriptValueBool(&result, 0);
    return result;
}

// (and operand...): false at the first operand that is false, without evaluating the ones after
// it, or else the last operand.
ScriptValue EvalScriptAnd(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, 1);
    for (ScriptCell* operand = expr->value.list->next; operand; operand = operand->next) {
        result = EvalScriptExpression(operand, scope);
        if (result.tag == SCRIPT_TAG_BOOL && result.i == 0) {
            return result;
        }
    }
    return result;
}

// (cond (test body...)... [(else body...)]): the last value of the first body whose test is not
// false, or the test's own value when that body is empty.
ScriptValue EvalScriptCond(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result, test;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    ScriptCell* clause = expr->value.list->next;
    while (clause) {
        ScriptCell* cell = clause->value.list;
        s32 matched;
        if (cell->value.tag == SCRIPT_FORM_ELSE) {
            matched = 1;
        } else {
            test = EvalScriptExpression(cell, scope);
            matched = 0;
            if (test.tag != SCRIPT_TAG_BOOL || test.i != 0) {
                matched = 1;
            }
            if (matched && !cell->next) {
                result = test;
            }
        }
        if (matched) {
            for (cell = cell->next; cell; cell = cell->next) {
                result = EvalScriptExpression(cell, scope);
            }
            clause = NULL;
        } else {
            clause = clause->next;
        }
    }
    return result;
}

// (case key ((constant...) body...)... [(else body...)]): the last value of the first body with a
// constant identical to the key (AreScriptValuesIdentical).
ScriptValue EvalScriptCase(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue compared[2];    // the key and a constant
    ScriptValue same;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    ScriptCell* key = expr->value.list->next;
    compared[0] = EvalScriptExpression(key, scope);
    ScriptCell* clause = key->next;
    while (clause) {
        ScriptCell* cell = clause->value.list;
        s32 matched;
        if (cell->value.tag == SCRIPT_FORM_ELSE) {
            matched = 1;
        } else {
            matched = 0;
            ScriptCell* constant = cell->value.list;
            while (constant) {
                compared[1] = constant->value;
                same = AreScriptValuesIdentical(2, compared, scope);
                if (same.tag == SCRIPT_TAG_BOOL && same.i != 0) {
                    matched = 1;
                    constant = NULL;
                } else {
                    constant = constant->next;
                }
            }
        }
        if (matched) {
            for (cell = cell->next; cell; cell = cell->next) {
                result = EvalScriptExpression(cell, scope);
            }
            clause = NULL;
        } else {
            clause = clause->next;
        }
    }
    return result;
}

// (let ((name value)...) body...): the last value of the body, evaluated in a new scope with the
// variables defined. The values are evaluated in the outer scope, so they do not see each other.
// Without a list of variables the body is evaluated in the current scope.
ScriptValue EvalScriptLet(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result, value, defined;
    ScriptCell* variables = expr->value.list->next;
    ScriptScope* bodyScope;
    if (variables->value.tag == SCRIPT_TAG_LIST) {
        bodyScope = NewScriptScope();
        for (ScriptCell* variable = variables->value.list; variable; variable = variable->next) {
            ScriptCell* name = variable->value.list;
            value = EvalScriptExpression(name->next, scope);
            defined = DefineScriptVariable(bodyScope, name->value.i, &value);
        }
        SetScriptScopeParent(bodyScope, scope);
    } else {
        bodyScope = scope;
    }
    for (ScriptCell* body = variables->next; body; body = body->next) {
        result = EvalScriptExpression(body, bodyScope);
    }
    return result;
}

// (while test body): evaluates the body for as long as the test is not false.
ScriptValue EvalScriptWhile(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue value;
    ScriptCell* test = expr->value.list->next;
    ScriptCell* body = test->next;
    for (;;) {
        value = EvalScriptExpression(test, scope);
        if (value.tag == SCRIPT_TAG_BOOL && value.i == 0) {
            break;
        }
        value = EvalScriptExpression(body, scope);
    }
    SetScriptValueTag(&value, SCRIPT_TAG_NOTHING);
    return value;
}

// (lambda (parameter...) body...): a closure of the function and the current scope.
ScriptValue EvalScriptLambda(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* params = expr->value.list->next;
    ScriptCell* body = params->next;
    ScriptClosure* closure = NewScriptClosure();
    closure->scope = scope;
    if (params->value.tag == SCRIPT_TAG_EMPTY_LIST) {
        closure->params = NULL;
    } else {
        closure->params = params->value.list;
    }
    closure->body = body;
    s32 takesRest = 0;
    s32 paramCount = 0;
    ScriptCell* param = closure->params;
    while (param) {
        if (param->value.tag == SCRIPT_FORM_REST) {
            takesRest = 1;
            param = NULL;
        } else {
            param = param->next;
            paramCount++;
        }
    }
    closure->paramCount = paramCount;
    closure->takesRest = takesRest;
    SetScriptValueClosure(&result, closure);
    return result;
}

// Evaluates a function's body, one expression or more, and returns the last one's value.
ScriptValue EvalScriptBody(ScriptCell* body, ScriptScope* scope)
{
    ScriptValue result;
    do {
        result = EvalScriptExpression(body, scope);
        body = body->next;
    } while (body);
    return result;
}

// (begin expression...): evaluates each in the current scope; the last one's value.
ScriptValue EvalScriptSequence(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    for (ScriptCell* cell = expr->value.list->next; cell; cell = cell->next) {
        result = EvalScriptExpression(cell, scope);
    }
    return result;
}

// (function argument...): calls a built-in, an object's method or a closure with the arguments'
// values. The number of arguments is not checked.
ScriptValue EvalScriptCall(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue function;
    ScriptValue value;
    ScriptValue args[SCRIPT_CALL_MAX_ARGS];
    s32 paramCount;
    ScriptBuiltin* builtin;
    ScriptBoundMethod* method;
    ScriptClosure* closure;
    s32 fixedCount;
    s32 takesRest;
    s32 i;

    ScriptCell* head = expr->value.list;
    function = EvalScriptExpression(head, scope);
    if (function.tag == SCRIPT_TAG_BUILTIN) {
        builtin = &g_scriptBuiltins[function.i];
        fixedCount = builtin->argCount;
        takesRest = builtin->takesRest;
    } else if (function.tag == SCRIPT_TAG_METHOD) {
        method = function.method;
        takesRest = 0;
        fixedCount = method->argCount;
    } else {
        closure = function.closure;
        fixedCount = closure->paramCount;
        takesRest = closure->takesRest;
    }
    ScriptCell* arg = head->next;
    paramCount = fixedCount + (takesRest != 0);
    s32 argCount = fixedCount;
    for (i = 0; i < fixedCount; i++) {
        value = EvalScriptExpression(arg, scope);
        args[i] = value;
        arg = arg->next;
    }
    // Gather the remaining arguments in a list, the last argument.
    if (takesRest) {
        ScriptCell* tail = NULL;
        ScriptCell* rest = NULL;
        ScriptCell* extra;
        for (extra = arg; extra; extra = extra->next) {
            ScriptCell* cell = NewScriptCell();
            cell->value = EvalScriptExpression(extra, scope);
            if (tail) {
                tail->next = cell;
                tail = cell;
            } else {
                tail = cell;
                rest = cell;
            }
            argCount++;
        }
        if (rest) {
            SetScriptValueList(&args[i], rest);
        } else {
            SetScriptValueTag(&args[i], SCRIPT_TAG_EMPTY_LIST);
        }
    }
    switch (function.tag) {
    case SCRIPT_TAG_BUILTIN:
        value = builtin->fn(argCount, args, scope);
        break;
    // The body runs in a new scope, under the one the closure was made in, with the parameters
    // defined as the arguments.
    case SCRIPT_TAG_CLOSURE: {
        closure = function.closure;
        ScriptScope* callScope = NewScriptScope();
        SetScriptScopeParent(callScope, closure->scope);
        ScriptCell* param = closure->params;
        for (i = 0; i < paramCount; i++) {
            ScriptValue defined;
            if (param->value.tag == SCRIPT_FORM_REST) {
                param = param->next;
            }
            defined = DefineScriptVariable(callScope, param->value.i, &args[i]);
            param = param->next;
        }
        value = EvalScriptBody(closure->body, callScope);
        break;
    }
    case SCRIPT_TAG_METHOD:
        value = method->fn(method->self, argCount, args);
        break;
    }
    return value;
}

// (import entry): makes the variables of another of the level's script entries visible in the
// current scope, evaluating the entry first if it has not been yet.
ScriptValue EvalScriptImport(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    s32 entry = expr->value.list->next->value.i;
    ScriptScope* imported = GetScriptEntryScope(entry, g_currentWorld);
    if (!imported) {
        result = EvalScriptEntry(entry, g_currentWorld);
        imported = GetScriptEntryScope(entry, g_currentWorld);
    }
    AddScriptScopeParent(scope, imported);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Evaluates an expression in a scope: a constant, a symbol, a special form or a call.
ScriptValue EvalScriptExpression(ScriptCell* expr, ScriptScope* scope)
{
    ScriptValue result;
    switch (expr->value.tag) {
    case SCRIPT_TAG_EMPTY_LIST:
    case SCRIPT_TAG_INT:
    case SCRIPT_TAG_FLOAT:
    case SCRIPT_TAG_VECTOR:
    case SCRIPT_TAG_MATRIX:
    case SCRIPT_TAG_QUADRATIC:
    case SCRIPT_TAG_FLOAT_PAIR:
    case SCRIPT_TAG_FLOAT_TRIPLE:
    case SCRIPT_TAG_BOOL:
    case SCRIPT_TAG_BUILTIN:
    case SCRIPT_TAG_OBJECT:
    case SCRIPT_TAG_METHOD:
        result = expr->value;
        break;
    case SCRIPT_TAG_SYMBOL:
        result = EvalScriptVariable(expr, scope);
        break;
    case SCRIPT_TAG_LIST: {
        ScriptCell* head = expr->value.list;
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

// Makes parent the scope's only parent.
void SetScriptScopeParent(ScriptScope* scope, ScriptScope* parent)
{
    scope->parents[0] = parent;
    scope->parentCount = 1;
}

void AddScriptScopeParent(ScriptScope* scope, ScriptScope* parent)
{
    scope->parents[scope->parentCount++] = parent;
}

// Defines a variable in the scope itself, hiding any other of the name. Returns nothing.
ScriptValue DefineScriptVariable(ScriptScope* scope, s32 key, ScriptValue* value)
{
    ScriptValue result;
    ScriptBinding* variable = NewScriptBinding();
    variable->key = key;
    variable->value = *value;
    variable->next = scope->variables;
    scope->variables = variable;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Changes the variable found through the scope chain, if there is one. Returns nothing.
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

// Whether the variable is defined (FindScriptVariable), with its value copied to *out when out is
// not null.
s32 LookupScriptVariable(ScriptScope* scope, s32 key, s32 searchParents, ScriptValue* out)
{
    ScriptValue* variable = FindScriptVariable(scope, key, searchParents);
    if (variable) {
        if (out) {
            *out = *variable;
        }
        return 1;
    }
    return 0;
}

// Returns the value of the variable with that key in the scope or, when searchParents is set, in the
// scopes above it, depth first; null when there is none.
ScriptValue* FindScriptVariable(ScriptScope* scope, s32 key, s32 searchParents)
{
    ScriptValue* found = NULL;
    scope->searching = 1;
    for (ScriptBinding* variable = scope->variables; variable; variable = variable->next) {
        if (variable->key == key) {
            found = &variable->value;
            goto done;
        }
    }
    if (searchParents) {
        for (s32 i = 0; i < scope->parentCount; i++) {
            ScriptScope* parent = scope->parents[i];
            if (!parent->searching) {
                found = FindScriptVariable(parent, key, searchParents);
                if (found) {
                    goto done;
                }
            }
        }
    }
done:
    scope->searching = 0;
    return found;
}

// Makes dst a copy of a scope, with the same parents and its own copies of the variables. The closures
// among them get the copy as their scope.
void CopyScriptScope(ScriptScope* src, ScriptScope* dst)
{
    dst->parentCount = src->parentCount;
    CopyMemory(dst->parents, src->parents, src->parentCount * sizeof(ScriptScope*));
    if (src->variables) {
        ScriptBinding* copy = NewScriptBinding();
        CopyScriptBindings(src->variables, copy, dst);
        dst->variables = copy;
    }
}

ScriptScope* NewScriptScope(void)
{
    ScriptScope* scope = (ScriptScope*)PopZeroedPoolEntry(&g_scriptScopePool);
    FillMemory(scope, 0, sizeof(ScriptScope));
    return scope;
}

// The scope pool's finalizer. There is nothing to free: the variables are entries of their own pool.
void DestroyScriptScope(ScriptScope* scope)
{
}

ScriptCollector::ScriptCollector()
{
}

ScriptCollector::~ScriptCollector()
{
}

void InitScriptCollector(ScriptCollector* self)
{
    self->rootScopeCount = 0;
    self->rootBindingListCount = 0;
}

void ShutDownScriptCollector(ScriptCollector* self)
{
}

// Keeps a scope, and all it leads to, for the rest of the level.
void AddScriptRootScope(ScriptCollector* self, ScriptScope* scope)
{
    for (s32 i = 0; i < self->rootScopeCount; i++) {
        if (self->rootScopes[i] == scope) {
            return;
        }
    }
    self->rootScopes[self->rootScopeCount++] = scope;
}

// Keeps an object's custom properties for the rest of the level.
void AddScriptRootBindingList(ScriptCollector* self, ScriptBindingList* list)
{
    self->rootBindingLists[self->rootBindingListCount++] = list;
}

void PushMarkedScope(ScriptCollector* self, ScriptScope* scope)
{
    self->scopes[self->scopeCount++] = scope;
}

ScriptScope* PopMarkedScope(ScriptCollector* self)
{
    if (self->scopeCount > 0) {
        return self->scopes[--self->scopeCount];
    }
    return NULL;
}

void PushMarkedList(ScriptCollector* self, ScriptCell* list)
{
    self->lists[self->listCount++] = list;
}

ScriptCell* PopMarkedList(ScriptCollector* self)
{
    if (self->listCount > 0) {
        return self->lists[--self->listCount];
    }
    return NULL;
}

void PushMarkedClosure(ScriptCollector* self, ScriptClosure* closure)
{
    self->closures[self->closureCount++] = closure;
}

ScriptClosure* PopMarkedClosure(ScriptCollector* self)
{
    if (self->closureCount > 0) {
        return self->closures[--self->closureCount];
    }
    return NULL;
}

// Called before a script runs. Until the next call the collector frees nothing made after this
// one, since the evaluator holds values in its locals, where the collector does not see them.
void SetScriptSweepStart(ScriptCollector* self)
{
    SetPoolSweepStart(&g_scriptCellPool);
    SetPoolSweepStart(&g_scriptScopePool);
    SetPoolSweepStart(&g_scriptBindingPool);
    SetPoolSweepStart(&g_scriptClosurePool);
    SetPoolSweepStart(&g_scriptMethodPool);
}

// Marks a scope, list or closure and leaves its contents to MarkReachableScriptValues, unless it
// was marked already.
static inline void MarkScriptScope(ScriptCollector* self, ScriptScope* scope)
{
    if (IsPoolEntryUnmarked(scope)) {
        MarkPoolEntry(scope);
        PushMarkedScope(self, scope);
    }
}

static inline void MarkScriptList(ScriptCollector* self, ScriptCell* list)
{
    if (IsPoolEntryUnmarked(list)) {
        MarkPoolEntry(list);
        PushMarkedList(self, list);
    }
}

static inline void MarkScriptClosure(ScriptCollector* self, ScriptClosure* closure)
{
    if (IsPoolEntryUnmarked(closure)) {
        MarkPoolEntry(closure);
        PushMarkedClosure(self, closure);
    }
}

// Marks what a value points to, if it is an entry of a pool.
static inline void MarkScriptValue(ScriptCollector* self, const ScriptValue* value)
{
    switch (value->tag) {
    case SCRIPT_TAG_LIST:
        MarkScriptList(self, value->list);
        break;
    case SCRIPT_TAG_CLOSURE:
        MarkScriptClosure(self, value->closure);
        break;
    case SCRIPT_TAG_METHOD:
        MarkPoolEntry(value->method);
        break;
    }
}

// Marks everything the scopes, closures and lists on the stacks lead to, until the stacks are empty.
void MarkReachableScriptValues(ScriptCollector* self)
{
    for (;;) {
        ScriptClosure* closure;
        ScriptCell* cell;
        ScriptScope* scope = PopMarkedScope(self);
        if (scope) {
            for (ScriptBinding* variable = scope->variables; variable; variable = variable->next) {
                MarkPoolEntry(variable);
                ScriptValue* value = &variable->value;
                switch (value->tag) {
                case SCRIPT_TAG_LIST:
                    cell = value->list;
                    MarkScriptList(self, cell);
                    break;
                case SCRIPT_TAG_CLOSURE:
                    closure = value->closure;
                    MarkScriptClosure(self, closure);
                    break;
                case SCRIPT_TAG_METHOD:
                    MarkPoolEntry(value->method);
                    break;
                }
            }
            for (s32 i = 0; i < scope->parentCount; i++) {
                MarkScriptScope(self, scope->parents[i]);
            }
            continue;
        }
        closure = PopMarkedClosure(self);
        if (closure) {
            for (ScriptCell* param = closure->params; param; param = param->next) {
                MarkPoolEntry(param);
            }
            MarkScriptList(self, closure->body);
            scope = closure->scope;
            MarkScriptScope(self, scope);
            continue;
        }
        cell = PopMarkedList(self);
        if (!cell) {
            return;
        }
        MarkScriptValue(self, &cell->value);
        cell = cell->next;
        if (cell) {
            MarkScriptList(self, cell);
        }
    }
}

// Collects the garbage of the five pools: marks what the root scopes, the objects' custom
// properties and the arguments of the script events still queued lead to, then frees the rest.
void CollectScriptGarbage(ScriptCollector* self)
{
    ClearPoolMarks(&g_scriptCellPool);
    ClearPoolMarks(&g_scriptScopePool);
    ClearPoolMarks(&g_scriptBindingPool);
    ClearPoolMarks(&g_scriptClosurePool);
    ClearPoolMarks(&g_scriptMethodPool);
    s32 scope = self->rootScopeCount;
    self->scopeCount = 0;
    self->listCount = 0;
    self->closureCount = 0;
    while (--scope >= 0) {
        MarkScriptScope(self, self->rootScopes[scope]);
    }
    s32 list = self->rootBindingListCount;
    while (--list >= 0) {
        for (ScriptBinding* property = self->rootBindingLists[list]->head; property; property = property->next) {
            MarkPoolEntry(property);
            MarkScriptValue(self, &property->value);
        }
    }
    for (QueuedCall* call = g_currentWorld->queuedCallHead; call; call = call->next) {
        if (call->fn == (QueuedCallFn)RunScriptEventHandler && call->eventArgs) {
            MarkScriptList(self, call->eventArgs);
        }
    }
    MarkReachableScriptValues(self);
    SweepPool(&g_scriptCellPool);
    SweepPool(&g_scriptScopePool);
    SweepPool(&g_scriptBindingPool);
    SweepPool(&g_scriptClosurePool);
    SweepPool(&g_scriptMethodPool);
}
