// SPDX-License-Identifier: CC0-1.0
// The script machine's value (ScriptValue, include/script_value.h), a tag and one word, its
// constructors, setters, comparison, deep copy and conversions; the chain and keyed-value records
// built of it; the reader of stored value chains (a level's scripts); and the five entry pools of
// the script machine's records (value nodes, scopes, keyed values, function records, host calls),
// with the static initializer that constructs them. The payloads of the vector, matrix, quadratic,
// pair and triple values come from the reference-counted slot pools of value_pools.cpp.
#include "common.h"
#include "entry_pool.h"
#include "script_value.h"
#include "script_builtin.h"
#include "shapes.h"
#include "functions/heap.h"
#include "functions/script_machine.h"
#include "functions/buffered_stream.h"
#include "functions/value_pools.h"
#include "functions/memory_compare.h"
#include "functions/memory_set.h"
#include "functions/value.h"
#include "functions/world.h"

// The tag byte of each node in a stored script value chain (ReadScriptList).
#define SCRIPT_STREAM_END 0xFF       // no node: the chain is empty
#define SCRIPT_STREAM_HAS_NEXT 0x80  // another node follows this one
#define SCRIPT_STREAM_TAG_MASK 0x7F  // the node's ScriptValueTag

// The size of a ScriptBoundMethod entry (three words: object, function, argument count).
#define SCRIPT_HOST_CALL_SIZE 12

// The entries of each script value pool (InitScriptValuePools).
#define SCRIPT_CELL_CAPACITY 8192
#define SCRIPT_SCOPE_CAPACITY 400
#define SCRIPT_BINDING_CAPACITY 2048
#define SCRIPT_CLOSURE_CAPACITY 2048
#define SCRIPT_METHOD_CAPACITY 128

// The five pools values are taken from (PopZeroedPoolEntry): InitScriptValuePools sets them up,
// ShutDownScriptValuePools empties them all. Built at startup: the file's static initializer,
// constructor and destructor are ConstructValuePools, ConstructValuePoolsAtStartup and
// DestroyValuePoolsAtExit.
EntryPool g_scriptCellPool;
EntryPool g_scriptScopePool;
EntryPool g_scriptBindingPool;
EntryPool g_scriptClosurePool;
EntryPool g_scriptMethodPool;

// Takes a ScriptBoundMethod entry from g_scriptMethodPool and clears its 12 bytes (ReadPropertyValue fills it).
ScriptBoundMethod* NewScriptBoundMethod(void)
{
    ScriptBoundMethod* entry = (ScriptBoundMethod*)PopZeroedPoolEntry(&g_scriptMethodPool);
    FillMemory(entry, 0, SCRIPT_HOST_CALL_SIZE);
    return entry;
}

// Copies a chain of script value nodes: clones each node's value (function records rebound to
// scope unless it is null) and makes a new node for each next link.
void CopyScriptList(ScriptCell* src, ScriptCell* dst, ScriptScope* scope)
{
    CloneScriptValue(&src->value, &dst->value, scope);
    if (src->next) {
        ScriptCell* copy = NewScriptCell();
        CopyScriptList(src->next, copy, scope);
        dst->next = copy;
    }
}

// Takes a node from the value node pool, clears it and constructs it (unset).
ScriptCell* NewScriptCell(void)
{
    return new (&g_scriptCellPool) ScriptCell;
}

// Pool callback: destroys the node's value (without freeing its memory).
void DestroyScriptCell(ScriptCell* self)
{
    self->~ScriptCell();
}

// Copies the record's five words into dst, using scope as its scope when it is not null and the
// source's own otherwise.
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

// Takes a record from the payload pool and clears it.
ScriptClosure* NewScriptClosure(void)
{
    return new (&g_scriptClosurePool) ScriptClosure;
}

// An unset value (tag -1).
ScriptValue::ScriptValue()
{
    tag = SCRIPT_TAG_UNSET;
}

// A copy of src (tag and word), with a reference added to its payload.
ScriptValue::ScriptValue(const ScriptValue& src)
{
    AddRefScriptValuePayload(&src);
    tag = src.tag;
    i = src.i;
}

// Releases the value's payload.
ScriptValue::~ScriptValue()
{
    ReleaseScriptValuePayload(this);
}

// Makes this a copy of src: adds a reference to src's payload, drops the one this had, then
// copies its tag and word.
ScriptValue& ScriptValue::operator=(const ScriptValue& src)
{
    AddRefScriptValuePayload(&src);
    ReleaseScriptValuePayload(this);
    tag = src.tag;
    i = src.i;
    return *this;
}

// Whether two script values are equal as plain data (not recursively): values of different tags are
// different; floats, vectors, matrices, pairs and triples by their numbers, bools by being zero or
// not, and ints, pointers, lists, functions and the like by their word.
s32 AreScriptValuesEqual(const ScriptValue* a, const ScriptValue* b)
{
    if (a->tag != b->tag)
        return 0;
    switch (a->tag) {
    // A float.
    case SCRIPT_TAG_FLOAT:
        return a->f == b->f;
    // A bool: both zero or both not.
    case SCRIPT_TAG_BOOL:
        return (!a->p && !b->p) || (a->p && b->p);
    // A matrix: its 16 floats.
    case SCRIPT_TAG_MATRIX:
        return CompareMemory(a->p, b->p, sizeof(Mat4A)) == 0;
    // A pair.
    case SCRIPT_TAG_FLOAT_PAIR:
        return a->v[0] == b->v[0] && a->v[1] == b->v[1];
    // A vector, a quadratic or a triple: three floats.
    case SCRIPT_TAG_VECTOR:
    case SCRIPT_TAG_QUADRATIC:
    case SCRIPT_TAG_FLOAT_TRIPLE:
        return a->v[0] == b->v[0] && a->v[1] == b->v[1] && a->v[2] == b->v[2];
    // Ints, symbols, built-ins, lists, functions, objects and host functions: the word.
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

// Copies the value src into dst: a list or a function record is copied recursively into new nodes
// (a function record rebound to scope unless it is null), a vector, matrix, pair or triple gets a
// new pooled payload with the same floats, and any other value is copied as it is.
void CloneScriptValue(const ScriptValue* src, ScriptValue* dst, ScriptScope* scope)
{
    dst->tag = src->tag;
    switch (src->tag) {
    // A list: a copy of its nodes.
    case SCRIPT_TAG_LIST: {
        ScriptCell* head = NewScriptCell();
        CopyScriptList(src->node, head, scope);
        dst->node = head;
        break;
    }
    // The pooled kinds: a new payload with the same numbers.
    case SCRIPT_TAG_VECTOR: {
        Vec4* p = (Vec4*)AcquireVectorPayload();
        *p = *src->vector;
        AddRefVectorPayload(p);
        dst->p = p;
        break;
    }
    case SCRIPT_TAG_MATRIX: {
        Mat4A* p = (Mat4A*)AcquireMatrixPayload();
        *p = *src->matrix;
        AddRefMatrixPayload(p);
        dst->p = p;
        break;
    }
    case SCRIPT_TAG_QUADRATIC: {
        Vec4* p = (Vec4*)AcquireQuadraticPayload();
        *p = *src->vector;
        AddRefQuadraticPayload(p);
        dst->p = p;
        break;
    }
    case SCRIPT_TAG_FLOAT_PAIR: {
        ScriptFloatPair* p = (ScriptFloatPair*)AcquirePairPayload();
        *p = *src->pair;
        AddRefPairPayload(p);
        dst->p = p;
        break;
    }
    case SCRIPT_TAG_FLOAT_TRIPLE: {
        ScriptFloatTriple* p = (ScriptFloatTriple*)AcquireTriplePayload();
        *p = *src->triple;
        AddRefTriplePayload(p);
        dst->p = p;
        break;
    }
    // A function record: a copy of the record.
    case SCRIPT_TAG_CLOSURE: {
        ScriptClosure* record = NewScriptClosure();
        CopyScriptClosure(src->rec, record, scope);
        dst->rec = record;
        break;
    }
    default:
        dst->p = src->p;
        break;
    }
}

// Drops the value's reference on its pooled payload when its tag is one of the pooled kinds
// (vector 0x16, matrix 0x17, quadratic 0x18, pair 0x19, triple 0x1A); other tags hold plain
// words.
void ReleaseScriptValuePayload(ScriptValue* self)
{
    switch (self->tag) {
    case SCRIPT_TAG_VECTOR: ReleaseVectorPayload(self->p); break;
    case SCRIPT_TAG_MATRIX: ReleaseMatrixPayload(self->p); break;
    case SCRIPT_TAG_QUADRATIC: ReleaseQuadraticPayload(self->p); break;
    case SCRIPT_TAG_FLOAT_PAIR: ReleasePairPayload(self->p); break;
    case SCRIPT_TAG_FLOAT_TRIPLE: ReleaseTriplePayload(self->p); break;
    }
}

// Adds a reference to the value's pooled payload (tags 0x16 to 0x1A, as in
// ReleaseScriptValuePayload) so a copy can share it.
void AddRefScriptValuePayload(const ScriptValue* self)
{
    switch (self->tag) {
    case SCRIPT_TAG_VECTOR: AddRefVectorPayload(self->p); break;
    case SCRIPT_TAG_MATRIX: AddRefMatrixPayload(self->p); break;
    case SCRIPT_TAG_QUADRATIC: AddRefQuadraticPayload(self->p); break;
    case SCRIPT_TAG_FLOAT_PAIR: AddRefPairPayload(self->p); break;
    case SCRIPT_TAG_FLOAT_TRIPLE: AddRefTriplePayload(self->p); break;
    }
}

// Releases the value's payload and sets just its tag (no payload), as in tag 0x22 for a result
// with no value.
void SetScriptValueTag(ScriptValue* self, s32 tag)
{
    ReleaseScriptValuePayload(self);
    self->tag = tag;
}

// Makes the value an int (tag 0x14).
void SetScriptValueInt(ScriptValue* self, s32 value)
{
    ReleaseScriptValuePayload(self);
    self->i = value;
    self->tag = SCRIPT_TAG_INT;
}

// Makes the value a float (tag 0x15).
void SetScriptValueFloat(ScriptValue* self, f32 value)
{
    ReleaseScriptValuePayload(self);
    self->f = value;
    self->tag = SCRIPT_TAG_FLOAT;
}

// Makes the value a bool (tag 0x1B), 1 for any nonzero flag.
void SetScriptValueBool(ScriptValue* self, s32 flag)
{
    ReleaseScriptValuePayload(self);
    if (flag != 0)
        self->i = 1;
    else
        self->i = 0;
    self->tag = SCRIPT_TAG_BOOL;
}

// Makes the value a symbol (tag 0x1C): p holds a name's key.
void SetScriptValueSymbol(ScriptValue* self, void* p)
{
    ReleaseScriptValuePayload(self);
    self->p = p;
    self->tag = SCRIPT_TAG_SYMBOL;
}

// Makes the value a built-in (tag 0x1D): value is its index into g_scriptBuiltins.
void SetScriptValueBuiltin(ScriptValue* self, s32 value)
{
    ReleaseScriptValuePayload(self);
    self->i = value;
    self->tag = SCRIPT_TAG_BUILTIN;
}

// Makes the value a chain of nodes (tag 0x1E).
void SetScriptValueList(ScriptValue* self, ScriptCell* node)
{
    ReleaseScriptValuePayload(self);
    self->node = node;
    self->tag = SCRIPT_TAG_LIST;
}

// Makes the value a record (tag 0x1F).
void SetScriptValueClosure(ScriptValue* self, ScriptClosure* rec)
{
    ReleaseScriptValuePayload(self);
    self->rec = rec;
    self->tag = SCRIPT_TAG_CLOSURE;
}

// Makes the value a vector (tag 0x16) pointing at the pooled payload v, taking a reference on
// it.
void SetScriptValueVector(ScriptValue* self, f32* v)
{
    AddRefVectorPayload(v);
    ReleaseScriptValuePayload(self);
    self->v = v;
    self->tag = SCRIPT_TAG_VECTOR;
}

// Makes the value a matrix (tag 0x17) pointing at the pooled payload v, taking a reference on it.
void SetScriptValueMatrix(ScriptValue* self, f32* v)
{
    AddRefMatrixPayload(v);
    ReleaseScriptValuePayload(self);
    self->v = v;
    self->tag = SCRIPT_TAG_MATRIX;
}

// Makes the value a quadratic (tag 0x18) pointing at the pooled payload v, taking a reference on
// it.
void SetScriptValueQuadratic(ScriptValue* self, f32* v)
{
    AddRefQuadraticPayload(v);
    ReleaseScriptValuePayload(self);
    self->v = v;
    self->tag = SCRIPT_TAG_QUADRATIC;
}

// Makes the value a pair (tag 0x19) pointing at the pooled payload v, taking a reference on it.
void SetScriptValuePair(ScriptValue* self, f32* v)
{
    AddRefPairPayload(v);
    ReleaseScriptValuePayload(self);
    self->v = v;
    self->tag = SCRIPT_TAG_FLOAT_PAIR;
}

// Makes the value a triple (tag 0x1A) pointing at the pooled payload v, taking a reference on it.
void SetScriptValueTriple(ScriptValue* self, f32* v)
{
    AddRefTriplePayload(v);
    ReleaseScriptValuePayload(self);
    self->v = v;
    self->tag = SCRIPT_TAG_FLOAT_TRIPLE;
}

// Makes the value an object (tag 0x20): p is the object.
void SetScriptValueObject(ScriptValue* self, void* p)
{
    ReleaseScriptValuePayload(self);
    self->p = p;
    self->tag = SCRIPT_TAG_OBJECT;
}

// Makes the value a host function (tag 0x21): value is the address of its ScriptBoundMethod.
void SetScriptValueMethod(ScriptValue* self, s32 value)
{
    ReleaseScriptValuePayload(self);
    self->tag = SCRIPT_TAG_METHOD;
    self->i = value;
}

// Gives the value as an int (tag 0x14): itself when it already is one, otherwise the float
// truncated.
ScriptValue ConvertScriptValueToInt(const ScriptValue* in)
{
    if (in->tag == SCRIPT_TAG_INT) {
        return *in;
    }
    ScriptValue converted;
    SetScriptValueInt(&converted, (s32)in->f);
    return converted;
}

// Gives the value as a float (tag 0x15): itself when it already is one, otherwise the int
// converted.
ScriptValue ConvertScriptValueToFloat(const ScriptValue* in)
{
    if (in->tag == SCRIPT_TAG_FLOAT) {
        return *in;
    }
    ScriptValue converted;
    SetScriptValueFloat(&converted, (f32)in->i);
    return converted;
}

// Reads a chain of script values (a program or data list) from a stream: each node is a tag byte
// (0xFF ends, bit 0x80 means a following node) and a payload by the tag (an int, float, bool,
// symbol, built-in, object, vector, matrix, quadratic, pair, triple, or a nested chain for SCRIPT_TAG_LIST).
// Gives the first node, or null for 0xFF.
ScriptCell* ReadScriptList(BufferedStream* stream)
{
    s32 tagByte = ReadBufferedU8(stream);
    if (tagByte == SCRIPT_STREAM_END) {
        return NULL;
    }
    s32 hasNext = tagByte & SCRIPT_STREAM_HAS_NEXT;
    ScriptCell* node = NewScriptCell();
    node->value.tag = tagByte & SCRIPT_STREAM_TAG_MASK;
    // A stream with extras carries five more 16-bit fields per node, skipped.
    if (g_scriptStreamHasDebugInfo) {
        ReadBufferedU16(stream);
        ReadBufferedU16(stream);
        ReadBufferedU16(stream);
        ReadBufferedU16(stream);
        ReadBufferedU16(stream);
    }
    switch (node->value.tag) {
    // The tags below SCRIPT_TAG_INT (the empty list and the operator nodes, ScriptFormKind) carry
    // no payload.
    case SCRIPT_TAG_EMPTY_LIST ... SCRIPT_TAG_INT - 1:
        break;
    // Int, float, bool, object, symbol and built-in: one word.
    case SCRIPT_TAG_INT:
        SetScriptValueInt(&node->value, ReadBufferedS32(stream));
        break;
    case SCRIPT_TAG_FLOAT:
        SetScriptValueFloat(&node->value, ReadBufferedFloat(stream));
        break;
    case SCRIPT_TAG_BOOL:
        SetScriptValueBool(&node->value, ReadBufferedU32(stream));
        break;
    case SCRIPT_TAG_OBJECT:
        SetScriptValueObject(&node->value, (void*)ReadBufferedU32(stream));
        break;
    case SCRIPT_TAG_SYMBOL:
        SetScriptValueSymbol(&node->value, (void*)ReadBufferedU32(stream));
        break;
    case SCRIPT_TAG_BUILTIN:
        SetScriptValueBuiltin(&node->value, ReadBufferedU32(stream));
        break;
    // Vector, matrix, quadratic, pair and triple: their floats in a new pooled payload.
    case SCRIPT_TAG_VECTOR: {
        f32* floats = AcquireVectorPayload();
        for (s32 i = 0; i < 3; i++) {
            floats[i] = ReadBufferedFloat(stream);
        }
        node->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValueVector(&node->value, floats);
        break;
    }
    case SCRIPT_TAG_MATRIX: {
        f32* floats = AcquireMatrixPayload();
        for (s32 i = 0; i < 16; i++) {
            floats[i] = ReadBufferedFloat(stream);
        }
        node->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValueMatrix(&node->value, floats);
        break;
    }
    case SCRIPT_TAG_QUADRATIC: {
        f32* floats = AcquireQuadraticPayload();
        for (s32 i = 0; i < 3; i++) {
            floats[i] = ReadBufferedFloat(stream);
        }
        node->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValueQuadratic(&node->value, floats);
        break;
    }
    case SCRIPT_TAG_FLOAT_PAIR: {
        f32* floats = AcquirePairPayload();
        floats[0] = ReadBufferedFloat(stream);
        floats[1] = ReadBufferedFloat(stream);
        node->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValuePair(&node->value, floats);
        break;
    }
    case SCRIPT_TAG_FLOAT_TRIPLE: {
        f32* floats = AcquireTriplePayload();
        floats[0] = ReadBufferedFloat(stream);
        floats[1] = ReadBufferedFloat(stream);
        floats[2] = ReadBufferedFloat(stream);
        node->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValueTriple(&node->value, floats);
        break;
    }
    // A nested chain.
    case SCRIPT_TAG_LIST:
        SetScriptValueList(&node->value, ReadScriptList(stream));
        break;
    }
    // The rest of the chain.
    if (hasNext) {
        node->next = ReadScriptList(stream);
    } else {
        node->next = NULL;
    }
    return node;
}

// Adds a new entry with the key and a copy of value at the head of the list, and gives back a
// value with tag 0x22.
ScriptValue AddScriptBinding(ScriptBindingList* list, s32 key, const ScriptValue* value)
{
    ScriptValue result;
    ScriptBinding* node = NewScriptBinding();
    node->key = key;
    node->value = *value;
    node->next = list->head;
    list->head = node;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Looks for key in the list and, if found, assigns value to that entry; either way it gives back
// a value with tag 0x22.
ScriptValue UpdateScriptBinding(ScriptBindingList* list, s32 key, const ScriptValue* value)
{
    for (ScriptBinding* node = list->head; node; node = node->next) {
        if (node->key == key) {
            ScriptValue result;
            node->value = *value;
            SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
            return result;
        }
    }
    ScriptValue result;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Looks for key in the list; if found, copies its value into *out when out is given, and gives 1,
// else 0.
s32 LookupScriptBinding(ScriptBindingList* list, s32 key, ScriptValue* out)
{
    ScriptBinding* node = list->head;
    while (node) {
        if (node->key == key) {
            if (out) {
                *out = node->value;
            }
            return 1;
        }
        node = node->next;
    }
    return 0;
}

// Makes a copy of the list's whole chain of keyed values in a new first node and sets it as out's
// head.
void CopyScriptBindingList(ScriptBindingList* self, ScriptBindingList* out)
{
    ScriptBinding* copy = NewScriptBinding();
    CopyScriptBindings(self->head, copy, NULL);
    out->head = copy;
}

// Allocates a keyed list (one word, its head) from front memory, empty.
ScriptBindingList* NewScriptBindingList(void)
{
    ScriptBindingList* list = (ScriptBindingList*)AllocateZeroedFrontMemory(sizeof(ScriptBindingList));
    FillMemory(list, 0, sizeof(ScriptBindingList));
    return list;
}

// Sets up the script value pools at startup: the mark roots, then the pools of 0x2000 value nodes,
// 0x190 scopes and 0x800 keyed values (each with the callback that cleans up an entry the
// collector frees), 0x800 function records (no callback), the five payload pools, and 0x80 host
// calls (no callback).
void InitScriptValuePools(void)
{
    InitScriptCollector(&g_scriptCollector);
    InitEntryPool(&g_scriptCellPool, sizeof(ScriptCell), SCRIPT_CELL_CAPACITY);
    g_scriptCellPool.removeCallback = (PoolFinalizerFn)DestroyScriptCell;
    InitEntryPool(&g_scriptScopePool, sizeof(ScriptScope), SCRIPT_SCOPE_CAPACITY);
    g_scriptScopePool.removeCallback = (PoolFinalizerFn)DestroyScriptScope;
    InitEntryPool(&g_scriptBindingPool, sizeof(ScriptBinding), SCRIPT_BINDING_CAPACITY);
    g_scriptBindingPool.removeCallback = (PoolFinalizerFn)DestroyScriptBinding;
    InitEntryPool(&g_scriptClosurePool, sizeof(ScriptClosure), SCRIPT_CLOSURE_CAPACITY);
    InitPayloadPools();
    InitEntryPool(&g_scriptMethodPool, SCRIPT_HOST_CALL_SIZE, SCRIPT_METHOD_CAPACITY);
}

// Shuts down the pools InitScriptValuePools set up, in the same order, and the mark roots.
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
