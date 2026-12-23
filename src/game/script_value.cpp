// SPDX-License-Identifier: CC0-1.0
// The script language's values (include/script_value.h): their constructors, setters, comparison,
// deep copy and conversions; the lists, closures and bindings built of them; the reader of the
// scripts a level stores; and the garbage-collected pools their records live in.
#include "common.h"
#include "entry_pool.h"
#include "script_collector.h"
#include "script_value.h"
#include "script_builtin.h"
#include "shapes.h"
#include "functions/heap.h"
#include "functions/script_machine.h"
#include "functions/buffered_stream.h"
#include "functions/script_memory.h"
#include "functions/memory_compare.h"
#include "functions/memory_set.h"
#include "functions/script_value.h"
#include "functions/world.h"

// The byte in front of each cell of a stored list (ReadScriptList).
#define SCRIPT_STREAM_END 0xFF       // no cell: the list is empty
#define SCRIPT_STREAM_HAS_NEXT 0x80  // another cell follows this one
#define SCRIPT_STREAM_TAG_MASK 0x7F  // the cell's ScriptValueTag

// How many entries each pool holds.
#define SCRIPT_CELL_CAPACITY 8192
#define SCRIPT_SCOPE_CAPACITY 400
#define SCRIPT_BINDING_CAPACITY 2048
#define SCRIPT_CLOSURE_CAPACITY 2048
#define SCRIPT_METHOD_CAPACITY 128

EntryPool g_scriptCellPool;
EntryPool g_scriptScopePool;
EntryPool g_scriptBindingPool;
EntryPool g_scriptClosurePool;
EntryPool g_scriptMethodPool;

ScriptBoundMethod* NewScriptBoundMethod(void)
{
    ScriptBoundMethod* method = (ScriptBoundMethod*)PopZeroedPoolEntry(&g_scriptMethodPool);
    FillMemory(method, 0, sizeof(ScriptBoundMethod));
    return method;
}

// Copies the list from src on into dst and new cells after it. The closures in it get scope as
// their own, unless it is null (CloneScriptValue).
void CopyScriptList(ScriptCell* src, ScriptCell* dst, ScriptScope* scope)
{
    CloneScriptValue(&src->value, &dst->value, scope);
    if (src->next) {
        ScriptCell* copy = NewScriptCell();
        CopyScriptList(src->next, copy, scope);
        dst->next = copy;
    }
}

// Takes a cell from the pool, its value unset.
ScriptCell* NewScriptCell(void)
{
    return new (&g_scriptCellPool) ScriptCell;
}

// The cell pool's finalizer: destroys the cell's value.
void DestroyScriptCell(ScriptCell* cell)
{
    cell->~ScriptCell();
}

// Copies a closure, giving it scope as its own unless it is null.
void CopyScriptClosure(ScriptClosure* src, ScriptClosure* dst, ScriptScope* scope)
{
    if (!scope) {
        scope = src->scope;
    }
    dst->scope = scope;
    dst->params = src->params;
    dst->paramCount = src->paramCount;
    dst->takesRest = src->takesRest;
    dst->body = src->body;
}

ScriptClosure* NewScriptClosure(void)
{
    return new (&g_scriptClosurePool) ScriptClosure;
}

ScriptValue::ScriptValue()
{
    tag = SCRIPT_TAG_UNSET;
}

ScriptValue::ScriptValue(const ScriptValue& src)
{
    AddRefScriptValuePayload(&src);
    tag = src.tag;
    i = src.i;
}

ScriptValue::~ScriptValue()
{
    ReleaseScriptValuePayload(this);
}

// Takes the reference before dropping its own, so that a value may be assigned to itself.
ScriptValue& ScriptValue::operator=(const ScriptValue& src)
{
    AddRefScriptValuePayload(&src);
    ReleaseScriptValuePayload(this);
    tag = src.tag;
    i = src.i;
    return *this;
}

// Whether two values are of the same kind and equal: payloads by their numbers, bools by their
// truth, and lists, closures, objects and methods only when they are the same one
// (CompareScriptValues looks inside lists and closures).
s32 AreScriptValuesEqual(const ScriptValue* a, const ScriptValue* b)
{
    if (a->tag != b->tag) {
        return 0;
    }
    switch (a->tag) {
    case SCRIPT_TAG_FLOAT:
        return a->f == b->f;
    case SCRIPT_TAG_BOOL:
        return (!a->i && !b->i) || (a->i && b->i);
    case SCRIPT_TAG_MATRIX:
        return CompareMemory(a->matrix, b->matrix, sizeof(Mat4A)) == 0;
    case SCRIPT_TAG_FLOAT_PAIR:
        return a->floats[0] == b->floats[0] && a->floats[1] == b->floats[1];
    case SCRIPT_TAG_VECTOR:
    case SCRIPT_TAG_QUADRATIC:
    case SCRIPT_TAG_FLOAT_TRIPLE:
        return a->floats[0] == b->floats[0] && a->floats[1] == b->floats[1] && a->floats[2] == b->floats[2];
    case SCRIPT_TAG_INT:
    case SCRIPT_TAG_SYMBOL:
    case SCRIPT_TAG_BUILTIN:
    case SCRIPT_TAG_LIST:
    case SCRIPT_TAG_CLOSURE:
    case SCRIPT_TAG_OBJECT:
    case SCRIPT_TAG_METHOD:
        return a->i == b->i;
    }
    return 1;
}

// Copies src deeply into dst, whose old value is not released: a payload, a list or a closure gets
// a copy of its own. The closures copied get scope as their own, unless it is null.
void CloneScriptValue(const ScriptValue* src, ScriptValue* dst, ScriptScope* scope)
{
    dst->tag = src->tag;
    switch (src->tag) {
    case SCRIPT_TAG_LIST: {
        ScriptCell* list = NewScriptCell();
        CopyScriptList(src->list, list, scope);
        dst->list = list;
        break;
    }
    case SCRIPT_TAG_VECTOR: {
        Vec4* vector = AcquireVectorPayload();
        *vector = *src->vector;
        AddRefVectorPayload(vector);
        dst->vector = vector;
        break;
    }
    case SCRIPT_TAG_MATRIX: {
        Mat4A* matrix = AcquireMatrixPayload();
        *matrix = *src->matrix;
        AddRefMatrixPayload(matrix);
        dst->matrix = matrix;
        break;
    }
    case SCRIPT_TAG_QUADRATIC: {
        PaddedQuadratic* quadratic = AcquireQuadraticPayload();
        *quadratic = *src->quadratic;
        AddRefQuadraticPayload(quadratic);
        dst->quadratic = quadratic;
        break;
    }
    case SCRIPT_TAG_FLOAT_PAIR: {
        ScriptFloatPair* pair = AcquirePairPayload();
        *pair = *src->pair;
        AddRefPairPayload(pair);
        dst->pair = pair;
        break;
    }
    case SCRIPT_TAG_FLOAT_TRIPLE: {
        ScriptFloatTriple* triple = AcquireTriplePayload();
        *triple = *src->triple;
        AddRefTriplePayload(triple);
        dst->triple = triple;
        break;
    }
    case SCRIPT_TAG_CLOSURE: {
        ScriptClosure* closure = NewScriptClosure();
        CopyScriptClosure(src->closure, closure, scope);
        dst->closure = closure;
        break;
    }
    default:
        dst->i = src->i;
        break;
    }
}

// Drops the value's reference to its payload, if it is of a kind that has one.
void ReleaseScriptValuePayload(ScriptValue* self)
{
    switch (self->tag) {
    case SCRIPT_TAG_VECTOR: ReleaseVectorPayload(self->vector); break;
    case SCRIPT_TAG_MATRIX: ReleaseMatrixPayload(self->matrix); break;
    case SCRIPT_TAG_QUADRATIC: ReleaseQuadraticPayload(self->quadratic); break;
    case SCRIPT_TAG_FLOAT_PAIR: ReleasePairPayload(self->pair); break;
    case SCRIPT_TAG_FLOAT_TRIPLE: ReleaseTriplePayload(self->triple); break;
    }
}

// Adds a reference to the value's payload, if it is of a kind that has one.
void AddRefScriptValuePayload(const ScriptValue* self)
{
    switch (self->tag) {
    case SCRIPT_TAG_VECTOR: AddRefVectorPayload(self->vector); break;
    case SCRIPT_TAG_MATRIX: AddRefMatrixPayload(self->matrix); break;
    case SCRIPT_TAG_QUADRATIC: AddRefQuadraticPayload(self->quadratic); break;
    case SCRIPT_TAG_FLOAT_PAIR: AddRefPairPayload(self->pair); break;
    case SCRIPT_TAG_FLOAT_TRIPLE: AddRefTriplePayload(self->triple); break;
    }
}

// The setters. Each releases the old payload; those of the payload kinds add a reference to the
// new one.

// Makes the value one that is only a tag: SCRIPT_TAG_NOTHING, SCRIPT_TAG_EMPTY_LIST or a form's
// operator.
void SetScriptValueTag(ScriptValue* self, s32 tag)
{
    ReleaseScriptValuePayload(self);
    self->tag = tag;
}

void SetScriptValueInt(ScriptValue* self, s32 value)
{
    ReleaseScriptValuePayload(self);
    self->i = value;
    self->tag = SCRIPT_TAG_INT;
}

void SetScriptValueFloat(ScriptValue* self, f32 value)
{
    ReleaseScriptValuePayload(self);
    self->f = value;
    self->tag = SCRIPT_TAG_FLOAT;
}

void SetScriptValueBool(ScriptValue* self, s32 value)
{
    ReleaseScriptValuePayload(self);
    if (value) {
        self->i = 1;
    } else {
        self->i = 0;
    }
    self->tag = SCRIPT_TAG_BOOL;
}

void SetScriptValueSymbol(ScriptValue* self, s32 key)
{
    ReleaseScriptValuePayload(self);
    self->i = key;
    self->tag = SCRIPT_TAG_SYMBOL;
}

void SetScriptValueBuiltin(ScriptValue* self, s32 index)
{
    ReleaseScriptValuePayload(self);
    self->i = index;
    self->tag = SCRIPT_TAG_BUILTIN;
}

void SetScriptValueList(ScriptValue* self, ScriptCell* list)
{
    ReleaseScriptValuePayload(self);
    self->list = list;
    self->tag = SCRIPT_TAG_LIST;
}

void SetScriptValueClosure(ScriptValue* self, ScriptClosure* closure)
{
    ReleaseScriptValuePayload(self);
    self->closure = closure;
    self->tag = SCRIPT_TAG_CLOSURE;
}

void SetScriptValueVector(ScriptValue* self, Vec4* vector)
{
    AddRefVectorPayload(vector);
    ReleaseScriptValuePayload(self);
    self->vector = vector;
    self->tag = SCRIPT_TAG_VECTOR;
}

void SetScriptValueMatrix(ScriptValue* self, Mat4A* matrix)
{
    AddRefMatrixPayload(matrix);
    ReleaseScriptValuePayload(self);
    self->matrix = matrix;
    self->tag = SCRIPT_TAG_MATRIX;
}

void SetScriptValueQuadratic(ScriptValue* self, PaddedQuadratic* quadratic)
{
    AddRefQuadraticPayload(quadratic);
    ReleaseScriptValuePayload(self);
    self->quadratic = quadratic;
    self->tag = SCRIPT_TAG_QUADRATIC;
}

void SetScriptValuePair(ScriptValue* self, ScriptFloatPair* pair)
{
    AddRefPairPayload(pair);
    ReleaseScriptValuePayload(self);
    self->pair = pair;
    self->tag = SCRIPT_TAG_FLOAT_PAIR;
}

void SetScriptValueTriple(ScriptValue* self, ScriptFloatTriple* triple)
{
    AddRefTriplePayload(triple);
    ReleaseScriptValuePayload(self);
    self->triple = triple;
    self->tag = SCRIPT_TAG_FLOAT_TRIPLE;
}

void SetScriptValueObject(ScriptValue* self, void* object)
{
    ReleaseScriptValuePayload(self);
    self->p = object;
    self->tag = SCRIPT_TAG_OBJECT;
}

void SetScriptValueMethod(ScriptValue* self, ScriptBoundMethod* method)
{
    ReleaseScriptValuePayload(self);
    self->tag = SCRIPT_TAG_METHOD;
    self->method = method;
}

// Returns the number as an int, truncating a float.
ScriptValue ConvertScriptValueToInt(const ScriptValue* value)
{
    if (value->tag == SCRIPT_TAG_INT) {
        return *value;
    }
    ScriptValue converted;
    SetScriptValueInt(&converted, (s32)value->f);
    return converted;
}

// Returns the number as a float.
ScriptValue ConvertScriptValueToFloat(const ScriptValue* value)
{
    if (value->tag == SCRIPT_TAG_FLOAT) {
        return *value;
    }
    ScriptValue converted;
    SetScriptValueFloat(&converted, (f32)value->i);
    return converted;
}

// Reads a list from a level and returns its first cell, or null when it is empty. Each cell is a byte
// (its tag, and whether another cell follows) and the value's data: a word, the payload's floats,
// or the cells of a nested list.
ScriptCell* ReadScriptList(BufferedStream* stream)
{
    s32 tagByte = ReadStreamU8(stream);
    if (tagByte == SCRIPT_STREAM_END) {
        return NULL;
    }
    s32 hasNext = tagByte & SCRIPT_STREAM_HAS_NEXT;
    ScriptCell* cell = NewScriptCell();
    cell->value.tag = tagByte & SCRIPT_STREAM_TAG_MASK;
    // A stream with debug info has five more fields in each cell.
    if (g_scriptStreamHasDebugInfo) {
        ReadStreamU16(stream);
        ReadStreamU16(stream);
        ReadStreamU16(stream);
        ReadStreamU16(stream);
        ReadStreamU16(stream);
    }
    // The payload kinds unset the tag before they set the value, which has no payload to release
    // yet.
    switch (cell->value.tag) {
    case SCRIPT_TAG_EMPTY_LIST ... SCRIPT_TAG_INT - 1:
        break;
    case SCRIPT_TAG_INT:
        SetScriptValueInt(&cell->value, ReadStreamS32(stream));
        break;
    case SCRIPT_TAG_FLOAT:
        SetScriptValueFloat(&cell->value, ReadStreamFloat(stream));
        break;
    case SCRIPT_TAG_BOOL:
        SetScriptValueBool(&cell->value, ReadStreamU32(stream));
        break;
    case SCRIPT_TAG_OBJECT:
        SetScriptValueObject(&cell->value, (void*)ReadStreamU32(stream));
        break;
    case SCRIPT_TAG_SYMBOL:
        SetScriptValueSymbol(&cell->value, ReadStreamU32(stream));
        break;
    case SCRIPT_TAG_BUILTIN:
        SetScriptValueBuiltin(&cell->value, ReadStreamU32(stream));
        break;
    case SCRIPT_TAG_VECTOR: {
        Vec4* vector = AcquireVectorPayload();
        f32* components = &vector->x;
        for (s32 i = 0; i < 3; i++) {
            components[i] = ReadStreamFloat(stream);
        }
        cell->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValueVector(&cell->value, vector);
        break;
    }
    case SCRIPT_TAG_MATRIX: {
        Mat4A* matrix = AcquireMatrixPayload();
        f32* elements = matrix->m[0];
        for (s32 i = 0; i < 16; i++) {
            elements[i] = ReadStreamFloat(stream);
        }
        cell->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValueMatrix(&cell->value, matrix);
        break;
    }
    case SCRIPT_TAG_QUADRATIC: {
        PaddedQuadratic* quadratic = AcquireQuadraticPayload();
        for (s32 i = 0; i < 3; i++) {
            quadratic->c[i] = ReadStreamFloat(stream);
        }
        cell->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValueQuadratic(&cell->value, quadratic);
        break;
    }
    case SCRIPT_TAG_FLOAT_PAIR: {
        ScriptFloatPair* pair = AcquirePairPayload();
        pair->v[0] = ReadStreamFloat(stream);
        pair->v[1] = ReadStreamFloat(stream);
        cell->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValuePair(&cell->value, pair);
        break;
    }
    case SCRIPT_TAG_FLOAT_TRIPLE: {
        ScriptFloatTriple* triple = AcquireTriplePayload();
        triple->v[0] = ReadStreamFloat(stream);
        triple->v[1] = ReadStreamFloat(stream);
        triple->v[2] = ReadStreamFloat(stream);
        cell->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValueTriple(&cell->value, triple);
        break;
    }
    case SCRIPT_TAG_LIST:
        SetScriptValueList(&cell->value, ReadScriptList(stream));
        break;
    }
    if (hasNext) {
        cell->next = ReadScriptList(stream);
    } else {
        cell->next = NULL;
    }
    return cell;
}

// Binds key to value ahead of the list's other bindings, without looking for an older binding of
// the key. Returns nothing.
ScriptValue AddScriptBinding(ScriptBindingList* list, s32 key, const ScriptValue* value)
{
    ScriptValue result;
    ScriptBinding* binding = NewScriptBinding();
    binding->key = key;
    binding->value = *value;
    binding->next = list->head;
    list->head = binding;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Changes the value bound to key, if there is one. Returns nothing.
ScriptValue UpdateScriptBinding(ScriptBindingList* list, s32 key, const ScriptValue* value)
{
    for (ScriptBinding* binding = list->head; binding; binding = binding->next) {
        if (binding->key == key) {
            ScriptValue result;
            binding->value = *value;
            SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
            return result;
        }
    }
    ScriptValue result;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Whether the list has a binding of key, with its value copied to *out when out is not null.
s32 LookupScriptBinding(ScriptBindingList* list, s32 key, ScriptValue* out)
{
    for (ScriptBinding* binding = list->head; binding; binding = binding->next) {
        if (binding->key == key) {
            if (out) {
                *out = binding->value;
            }
            return 1;
        }
    }
    return 0;
}

// Makes dst a deep copy of src, which must not be empty.
void CopyScriptBindingList(ScriptBindingList* src, ScriptBindingList* dst)
{
    ScriptBinding* copy = NewScriptBinding();
    CopyScriptBindings(src->head, copy, NULL);
    dst->head = copy;
}

// Allocates an empty list of custom properties from front memory.
ScriptBindingList* NewScriptBindingList(void)
{
    ScriptBindingList* list = (ScriptBindingList*)AllocateZeroedFrontMemory(sizeof(ScriptBindingList));
    FillMemory(list, 0, sizeof(ScriptBindingList));
    return list;
}

// Sets up the collector and every pool for a level, from front memory.
void InitScriptValuePools(void)
{
    InitScriptCollector(&g_scriptCollector);
    InitEntryPool(&g_scriptCellPool, sizeof(ScriptCell), SCRIPT_CELL_CAPACITY);
    g_scriptCellPool.finalizer = (PoolFinalizerFn)DestroyScriptCell;
    InitEntryPool(&g_scriptScopePool, sizeof(ScriptScope), SCRIPT_SCOPE_CAPACITY);
    g_scriptScopePool.finalizer = (PoolFinalizerFn)DestroyScriptScope;
    InitEntryPool(&g_scriptBindingPool, sizeof(ScriptBinding), SCRIPT_BINDING_CAPACITY);
    g_scriptBindingPool.finalizer = (PoolFinalizerFn)DestroyScriptBinding;
    InitEntryPool(&g_scriptClosurePool, sizeof(ScriptClosure), SCRIPT_CLOSURE_CAPACITY);
    InitPayloadPools();
    InitEntryPool(&g_scriptMethodPool, sizeof(ScriptBoundMethod), SCRIPT_METHOD_CAPACITY);
}

void ShutDownScriptValuePools(void)
{
    ShutDownEntryPool(&g_scriptCellPool);
    ShutDownEntryPool(&g_scriptScopePool);
    ShutDownEntryPool(&g_scriptBindingPool);
    ShutDownEntryPool(&g_scriptClosurePool);
    ShutDownPayloadPools();
    ShutDownEntryPool(&g_scriptMethodPool);
    ShutDownScriptCollector(&g_scriptCollector);
}
