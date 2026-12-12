// SPDX-License-Identifier: CC0-1.0
// 0x11AE78 to 0x11C128 (.rodata from 0x2492F0, .data from 0x25C250): the script machine's value
// (ScriptValue, include/script_value.h), a tag and one word, its constructors, setters,
// comparison, deep copy and conversions; the chain and keyed-value records built of it; the
// reader of stored value chains (a level's scripts); and the five entry pools of the script
// machine's records (value nodes, scopes, keyed values, function records, host calls), with the
// static initializer that constructs them. The payloads of the vector, matrix,
// quadratic, pair and triple values come from the reference-counted slot pools of
// value_pools.cpp. Its name is ours, after the value.
#include "common.h"
#include "asm_functions.h"
#include "entry_pool.h"
#include "script_value.h"
#include "script_builtin.h"
#include "buffered_stream.h"
#include "shapes.h"
#include "functions/heap.h"
#include "functions/script_machine.h"
#include "functions/buffered_stream.h"
#include "functions/value_pools.h"

// The payloads of tags 0x19 and 0x1A as CloneScriptValue copies them (the pool does not align
// them, so their first two words are copied as one unaligned doubleword).
struct PairPayload { U64P xy; };
struct TriplePayload { U64P xy; s32 z; };

extern MarkStacks g_markStacks;
extern u32 g_scriptStreamExtras;

// The tag byte of each node in a stored script value chain (ReadScriptValueChain).
#define SCRIPT_STREAM_END 0xFF       // no node: the chain is empty
#define SCRIPT_STREAM_HAS_NEXT 0x80  // another node follows this one
#define SCRIPT_STREAM_TAG_MASK 0x7F  // the node's ScriptValueTag

// The size of a ScriptHostCall entry (three words: object, function, argument count).
#define SCRIPT_HOST_CALL_SIZE 12

// The five pools values are taken from (TakePoolEntry): InitScriptValuePools sets them up, ShutDownScriptValuePools
// empties them all. Built at startup: the compiler's initializer, constructor and destructor for this
// file are ConstructValuePools, ConstructValuePoolsAtStartup and DestroyValuePoolsAtExit (layout/us/generated.tsv).
EntryPool g_valueNodePool;
EntryPool g_scopePool;
EntryPool g_keyedValuePool;
EntryPool g_functionRecordPool;
EntryPool g_hostCallPool;

// Takes a ScriptHostCall entry from g_hostCallPool and clears its 12 bytes (ReadPropertyValue fills it).
void* NewScriptHostCall(void)
{
    void* entry = TakePoolEntry(&g_hostCallPool);
    FillMemory(entry, 0, SCRIPT_HOST_CALL_SIZE);
    return entry;
}

// Copies a chain of script value nodes: clones each node's value and makes a new node for each
// next link.
void CopyScriptValueChain(ScriptValueNode* src, ScriptValueNode* dst, s32 first)
{
    CloneScriptValue(&src->value, &dst->value, first);
    if (src->next != 0) {
        ScriptValueNode* copy = NewScriptValueNode();
        CopyScriptValueChain(src->next, copy, first);
        dst->next = copy;
    }
}

// Takes a node from the value node pool, clears it and constructs it (unset).
ScriptValueNode* NewScriptValueNode(void)
{
    return new (&g_valueNodePool) ScriptValueNode;
}

// Pool callback: destroys the node's value (without freeing its memory).
void DestroyScriptValueNode(ScriptValueNode* self)
{
    self->~ScriptValueNode();
}

// Copies the record's five words into dst, using first as the first word when it is nonzero and
// the source's own otherwise.
void CopyScriptFunctionRecord(ScriptFunctionRecord* src, ScriptFunctionRecord* dst, s32 first)
{
    if (first == 0) {
        first = src->scope;
    }
    dst->scope = first;
    dst->params = src->params;
    dst->paramCount = src->paramCount;
    dst->takesRest = src->takesRest;
    dst->body = src->body;
}

// Takes a record from the payload pool and clears it.
ScriptFunctionRecord* NewScriptFunctionRecord(void)
{
    return new (&g_functionRecordPool) ScriptFunctionRecord;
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
        return (a->p == 0 && b->p == 0) || (a->p != 0 && b->p != 0);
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
    case SCRIPT_TAG_FUNCTION:
    case SCRIPT_TAG_OBJECT:
    case SCRIPT_TAG_HOST_FUNCTION:
        return a->i == b->i;
    }
    return 1;
}

// Copies the value src into dst: a list or a function record is copied recursively into new nodes,
// a vector, matrix, pair or triple gets a new pooled payload with the same floats, and any other
// value is copied as it is.
void CloneScriptValue(const ScriptValue* src, ScriptValue* dst, s32 first)
{
    dst->tag = src->tag;
    switch (src->tag) {
    // A list: a copy of its nodes.
    case SCRIPT_TAG_LIST: {
        ScriptValueNode* head = NewScriptValueNode();
        CopyScriptValueChain(src->node, head, first);
        dst->node = head;
        break;
    }
    // The pooled kinds: a new payload with the same numbers.
    case SCRIPT_TAG_VECTOR: {
        Quad16* p = (Quad16*)AcquireVectorPayload();
        *p = *(Quad16*)src->p;
        AddRefVectorPayload(p);
        dst->p = p;
        break;
    }
    case SCRIPT_TAG_MATRIX: {
        Mat4A* p = (Mat4A*)AcquireMatrixPayload();
        *p = *(Mat4A*)src->p;
        AddRefMatrixPayload(p);
        dst->p = p;
        break;
    }
    case SCRIPT_TAG_QUADRATIC: {
        Quad16* p = (Quad16*)AcquireQuadraticPayload();
        *p = *(Quad16*)src->p;
        AddRefQuadraticPayload(p);
        dst->p = p;
        break;
    }
    case SCRIPT_TAG_FLOAT_PAIR: {
        PairPayload* p = (PairPayload*)AcquirePairPayload();
        *p = *(PairPayload*)src->p;
        AddRefPairPayload(p);
        dst->p = p;
        break;
    }
    case SCRIPT_TAG_FLOAT_TRIPLE: {
        TriplePayload* p = (TriplePayload*)AcquireTriplePayload();
        *p = *(TriplePayload*)src->p;
        AddRefTriplePayload(p);
        dst->p = p;
        break;
    }
    // A function record: a copy of the record.
    case SCRIPT_TAG_FUNCTION: {
        ScriptFunctionRecord* record = NewScriptFunctionRecord();
        CopyScriptFunctionRecord(src->rec, record, first);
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
void SetScriptValueChain(ScriptValue* self, ScriptValueNode* node)
{
    ReleaseScriptValuePayload(self);
    self->node = node;
    self->tag = SCRIPT_TAG_LIST;
}

// Makes the value a record (tag 0x1F).
void SetScriptValueFunction(ScriptValue* self, ScriptFunctionRecord* rec)
{
    ReleaseScriptValuePayload(self);
    self->rec = rec;
    self->tag = SCRIPT_TAG_FUNCTION;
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

// Makes the value a host function (tag 0x21): value is the address of its ScriptHostCall.
void SetScriptValueHostFunction(ScriptValue* self, s32 value)
{
    ReleaseScriptValuePayload(self);
    self->tag = SCRIPT_TAG_HOST_FUNCTION;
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
ScriptValueNode* ReadScriptValueChain(BufferedStream* stream)
{
    s32 tagByte = ReadBufferedU8(stream);
    if (tagByte == SCRIPT_STREAM_END) {
        return 0;
    }
    s32 hasNext = tagByte & SCRIPT_STREAM_HAS_NEXT;
    ScriptValueNode* node = NewScriptValueNode();
    node->value.tag = tagByte & SCRIPT_STREAM_TAG_MASK;
    // A stream with extras carries five more 16-bit fields per node, skipped.
    if (g_scriptStreamExtras) {
        ReadBufferedU16(stream);
        ReadBufferedU16(stream);
        ReadBufferedU16(stream);
        ReadBufferedU16(stream);
        ReadBufferedU16(stream);
    }
    switch (node->value.tag) {
    // Tags 0 to 19 carry no payload.
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
    case 16:
    case 17:
    case 18:
    case 19:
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
        f32* floats = (f32*)AcquireVectorPayload();
        for (s32 i = 0; i < 3; i++) {
            floats[i] = ReadBufferedFloat(stream);
        }
        node->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValueVector(&node->value, floats);
        break;
    }
    case SCRIPT_TAG_MATRIX: {
        f32* floats = (f32*)AcquireMatrixPayload();
        for (s32 i = 0; i < 16; i++) {
            floats[i] = ReadBufferedFloat(stream);
        }
        node->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValueMatrix(&node->value, floats);
        break;
    }
    case SCRIPT_TAG_QUADRATIC: {
        f32* floats = (f32*)AcquireQuadraticPayload();
        for (s32 i = 0; i < 3; i++) {
            floats[i] = ReadBufferedFloat(stream);
        }
        node->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValueQuadratic(&node->value, floats);
        break;
    }
    case SCRIPT_TAG_FLOAT_PAIR: {
        f32* floats = (f32*)AcquirePairPayload();
        floats[0] = ReadBufferedFloat(stream);
        floats[1] = ReadBufferedFloat(stream);
        node->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValuePair(&node->value, floats);
        break;
    }
    case SCRIPT_TAG_FLOAT_TRIPLE: {
        f32* floats = (f32*)AcquireTriplePayload();
        floats[0] = ReadBufferedFloat(stream);
        floats[1] = ReadBufferedFloat(stream);
        floats[2] = ReadBufferedFloat(stream);
        node->value.tag = SCRIPT_TAG_UNSET;
        SetScriptValueTriple(&node->value, floats);
        break;
    }
    // A nested chain.
    case SCRIPT_TAG_LIST:
        SetScriptValueChain(&node->value, ReadScriptValueChain(stream));
        break;
    }
    // The rest of the chain.
    if (hasNext) {
        node->next = ReadScriptValueChain(stream);
    } else {
        node->next = 0;
    }
    return node;
}

// Adds a new entry with the key and a copy of value at the head of the list, and gives back a
// value with tag 0x22.
ScriptValue AddKeyedValue(KeyedScriptValueList* list, s32 key, const ScriptValue* value)
{
    ScriptValue result;
    KeyedScriptValue* node = NewKeyedValue();
    node->key = key;
    node->value = *value;
    node->next = list->head;
    list->head = node;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Looks for key in the list and, if found, assigns value to that entry; either way it gives back
// a value with tag 0x22.
ScriptValue UpdateKeyedValue(KeyedScriptValueList* list, s32 key, const ScriptValue* value)
{
    for (KeyedScriptValue* node = list->head; node != 0; node = node->next) {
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
s32 FindKeyedValue(KeyedScriptValueList* list, s32 key, ScriptValue* out)
{
    KeyedScriptValue* node = list->head;
    while (node != 0) {
        if (node->key == key) {
            if (out != 0) {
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
void CopyKeyedList(KeyedScriptValueList* self, KeyedScriptValueList* out)
{
    KeyedScriptValue* copy = NewKeyedValue();
    CopyKeyedValueChain(self->head, copy, 0);
    out->head = copy;
}

// Allocates a keyed list (one word, its head) from front memory, empty.
KeyedScriptValueList* NewKeyedList(void)
{
    KeyedScriptValueList* list = (KeyedScriptValueList*)AllocateZeroedFrontMemory(sizeof(KeyedScriptValueList));
    FillMemory(list, 0, sizeof(KeyedScriptValueList));
    return list;
}

// Sets up the script value pools at startup: the mark roots, then the pools of 0x2000 value nodes,
// 0x190 scopes and 0x800 keyed values (each with the callback that cleans up an entry the
// collector frees), 0x800 function records (no callback), the five payload pools, and 0x80 host
// calls (no callback).
void InitScriptValuePools(void)
{
    ResetMarkRoots(&g_markStacks);
    InitEntryPool(&g_valueNodePool, sizeof(ScriptValueNode), 0x2000);
    g_valueNodePool.removeCallback = (PoolRemoveFn)DestroyScriptValueNode;
    InitEntryPool(&g_scopePool, sizeof(ScriptScope), 0x190);
    g_scopePool.removeCallback = (PoolRemoveFn)ReleaseScriptScope;
    InitEntryPool(&g_keyedValuePool, sizeof(KeyedScriptValue), 0x800);
    g_keyedValuePool.removeCallback = (PoolRemoveFn)DestroyKeyedValue;
    InitEntryPool(&g_functionRecordPool, sizeof(ScriptFunctionRecord), 0x800);
    InitPayloadPools();
    InitEntryPool(&g_hostCallPool, SCRIPT_HOST_CALL_SIZE, 0x80);
}

// Shuts down the pools InitScriptValuePools set up, in the same order, and the mark roots.
void ShutDownScriptValuePools(void)
{
    ShutDownEntryPool(&g_valueNodePool);
    ShutDownEntryPool(&g_scopePool);
    ShutDownEntryPool(&g_keyedValuePool);
    ShutDownEntryPool(&g_functionRecordPool);
    ShutDownPayloadPools();
    ShutDownEntryPool(&g_hostCallPool);
    ShutDownMarkRoots(&g_markStacks);
}
