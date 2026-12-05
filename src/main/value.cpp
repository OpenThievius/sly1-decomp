// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "asm_functions.h"
#include "entry_pool.h"
#include "script_value.h"
#include "buffered_stream.h"
#include "shapes.h"
#include "functions/heap.h"
#include "functions/script_machine.h"
#include "functions/buffered_stream.h"
#include "functions/value_pools.h"

// The payloads of tags 0x19 and 0x1A as CloneScriptValue copies them (ldl/ldr for the first two
// words: the pool does not align them).
struct PairPayload { U64P xy; };
struct TriplePayload { U64P xy; s32 z; };

extern u8 g_markStacks[];
extern u32 g_scriptStreamExtras;

// The tag byte of each node in a stored script value chain (ReadScriptValueChain).
#define SCRIPT_STREAM_END 0xFF       // no node: the chain is empty
#define SCRIPT_STREAM_HAS_NEXT 0x80  // another node follows this one
#define SCRIPT_STREAM_TAG_MASK 0x7F  // the node's ScriptValueTag

extern "C" void* FillMemory(void* p, s32 value, s32 size);

// The five pools values are taken from (TakePoolEntry): InitScriptValuePools sets them up, ShutDownScriptValuePools
// empties them all. Built at startup: the compiler's initialiser, constructor and destructor for this
// file are ConstructValuePools, ConstructValuePoolsAtStartup and DestroyValuePoolsAtExit (config/us/generated.tsv).
EntryPool g_valueNodePool;
EntryPool g_scopePool;
EntryPool g_keyedValuePool;
EntryPool g_payloadPool;
EntryPool g_propertyRefPool;

// Takes an entry from the property ref pool and clears its 12 bytes.
void* TakeZeroedPoolEntry(void)
{
    void* entry = TakePoolEntry(&g_propertyRefPool);
    FillMemory(entry, 0, 12);
    return entry;
}

// Copies a chain of script value nodes: clones each node's value and makes a new node for each
// next link.
void CopyScriptValueChain(ScriptValueNode* src, ScriptValueNode* dst, s32 first)
{
    CloneScriptValue(src, dst, first);
    if (src->next != 0) {
        ScriptValueNode* copy = NewScriptValueNode();
        CopyScriptValueChain(src->next, copy, first);
        dst->next = copy;
    }
}

// Takes a node from the value node pool, clears it and gives it the tag SCRIPT_TAG_UNSET (empty).
ScriptValueNode* NewScriptValueNode(void)
{
    ScriptValueNode* node = (ScriptValueNode*)TakePoolEntry(&g_valueNodePool);
    FillMemory(node, 0, sizeof(ScriptValueNode));
    InitScriptValue(node);
    node->tag = SCRIPT_TAG_UNSET;
    return node;
}

// Pool callback: destroys the node's value (without freeing its memory).
void DestroyScriptValueNode(ScriptValueNode* self)
{
    DestroyScriptValue(self, 2);
}

// Copies the record's five words into dst, using first as the first word when it is nonzero and
// the source's own otherwise.
void CopyScriptValueRecord(ScriptValueRecord* src, ScriptValueRecord* dst, s32 first)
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
ScriptValueRecord* NewScriptValueRecord(void)
{
    ScriptValueRecord* record = (ScriptValueRecord*)TakePoolEntry(&g_payloadPool);
    FillMemory(record, 0, sizeof(ScriptValueRecord));
    return record;
}

// Gives the value the tag -1 (empty).
ScriptValue* InitScriptValue(ScriptValue* self)
{
    self->tag = SCRIPT_TAG_UNSET;
    return self;
}

// Makes self a copy of src (tag and word) and adds a reference to its payload.
ScriptValue* CopyConstructScriptValue(ScriptValue* self, const ScriptValue* src)
{
    AddRefScriptValuePayload(src);
    self->tag = src->tag;
    self->i = src->i;
    return self;
}

// Releases the value's payload and, when bit 0 of flags is set, frees the value's memory.
void DestroyScriptValue(ScriptValue* self, s32 flags)
{
    ReleaseScriptValuePayload(self);
    if (flags & 1) {
        FreeObjectMemory(self);
    }
}

// Makes self a copy of src: adds a reference to src's payload, drops the one self had, then
// copies its tag and word.
ScriptValue* AssignScriptValue(ScriptValue* self, const ScriptValue* src)
{
    AddRefScriptValuePayload(src);
    ReleaseScriptValuePayload(self);
    self->tag = src->tag;
    self->i = src->i;
    return self;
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
    case SCRIPT_TAG_BOOL: {
        s32 equal = 0;
        if ((a->p == 0 && b->p == 0) || (a->p != 0 && b->p != 0))
            equal = 1;
        return equal;
    }
    // A matrix: its 16 floats.
    case SCRIPT_TAG_MATRIX:
        return CompareMemory(a->p, b->p, sizeof(Mat4A)) == 0;
    // A pair.
    case SCRIPT_TAG_FLOAT_PAIR: {
        f32* floatsA = a->v;
        f32* floatsB = b->v;
        s32 equal = 0;
        if (floatsA[0] == floatsB[0] && floatsA[1] == floatsB[1])
            equal = 1;
        return equal;
    }
    // Vector A, vector B or a triple: three floats.
    case SCRIPT_TAG_VECTOR:
    case SCRIPT_TAG_VECTOR4:
    case SCRIPT_TAG_FLOAT_TRIPLE: {
        f32* floatsA = a->v;
        f32* floatsB = b->v;
        s32 equal = 0;
        if (floatsA[0] == floatsB[0] && floatsA[1] == floatsB[1] && floatsA[2] == floatsB[2])
            equal = 1;
        return equal;
    }
    // Ints, pointers, lists, functions and the other word-sized kinds.
    case SCRIPT_TAG_INT:
    case SCRIPT_TAG_POINTER:
    case SCRIPT_TAG_BUILTIN:
    case SCRIPT_TAG_LIST:
    case SCRIPT_TAG_FUNCTION:
    case SCRIPT_TAG_REF:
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
        Quad16* p = (Quad16*)AcquireVectorAPayload();
        *p = *(Quad16*)src->p;
        (void)AddRefVectorAPayload(p);
        dst->p = p;
        break;
    }
    case SCRIPT_TAG_MATRIX: {
        Mat4A* p = (Mat4A*)AcquireMatrixPayload();
        *p = *(Mat4A*)src->p;
        (void)AddRefMatrixPayload(p);
        dst->p = p;
        break;
    }
    case SCRIPT_TAG_VECTOR4: {
        Quad16* p = (Quad16*)AcquireVectorBPayload();
        *p = *(Quad16*)src->p;
        (void)AddRefVectorBPayload(p);
        dst->p = p;
        break;
    }
    case SCRIPT_TAG_FLOAT_PAIR: {
        PairPayload* p = (PairPayload*)AcquirePairPayload();
        *p = *(PairPayload*)src->p;
        (void)AddRefPairPayload(p);
        dst->p = p;
        break;
    }
    case SCRIPT_TAG_FLOAT_TRIPLE: {
        TriplePayload* p = (TriplePayload*)AcquireTriplePayload();
        *p = *(TriplePayload*)src->p;
        (void)AddRefTriplePayload(p);
        dst->p = p;
        break;
    }
    // A function record: a copy of the record.
    case SCRIPT_TAG_FUNCTION: {
        ScriptValueRecord* record = NewScriptValueRecord();
        CopyScriptValueRecord(src->rec, record, first);
        dst->rec = record;
        break;
    }
    default:
        dst->p = src->p;
        break;
    }
}

// Drops the value's reference on its pooled payload when its tag is one of the pooled kinds
// (vector A 0x16, matrix 0x17, vector B 0x18, pair 0x19, triple 0x1A); other tags hold plain
// words.
void ReleaseScriptValuePayload(ScriptValue* self)
{
    switch (self->tag) {
    case SCRIPT_TAG_VECTOR: ReleaseVectorAPayload(self->p); break;
    case SCRIPT_TAG_MATRIX: ReleaseMatrixPayload(self->p); break;
    case SCRIPT_TAG_VECTOR4: ReleaseVectorBPayload(self->p); break;
    case SCRIPT_TAG_FLOAT_PAIR: ReleasePairPayload(self->p); break;
    case SCRIPT_TAG_FLOAT_TRIPLE: ReleaseTriplePayload(self->p); break;
    }
}

// Adds a reference to the value's pooled payload (tags 0x16 to 0x1A, as in
// ReleaseScriptValuePayload) so a copy can share it.
void AddRefScriptValuePayload(const ScriptValue* self)
{
    switch (self->tag) {
    case SCRIPT_TAG_VECTOR: AddRefVectorAPayload(self->p); break;
    case SCRIPT_TAG_MATRIX: AddRefMatrixPayload(self->p); break;
    case SCRIPT_TAG_VECTOR4: AddRefVectorBPayload(self->p); break;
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

// Makes the value a pointer (tag 0x1C).
void SetScriptValuePointer(ScriptValue* self, void* p)
{
    ReleaseScriptValuePayload(self);
    self->p = p;
    self->tag = SCRIPT_TAG_POINTER;
}

// Makes the value an int of tag 0x1D.
void SetScriptValueIntB(ScriptValue* self, s32 value)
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
void SetScriptValueRecord(ScriptValue* self, ScriptValueRecord* rec)
{
    ReleaseScriptValuePayload(self);
    self->rec = rec;
    self->tag = SCRIPT_TAG_FUNCTION;
}

// Makes the value a vector A (tag 0x16) pointing at the pooled payload v, taking a reference on
// it.
void SetScriptValueVectorA(ScriptValue* self, f32* v)
{
    AddRefVectorAPayload(v);
    ReleaseScriptValuePayload(self);
    self->v = v;
    self->tag = SCRIPT_TAG_VECTOR;
}

// Makes the value a matrix (tag 0x17) pointing at the pooled payload v, taking a reference on it.
void SetScriptValueMatrix(ScriptValue* self, f32* v)
{
    (void)AddRefMatrixPayload(v);
    ReleaseScriptValuePayload(self);
    self->v = v;
    self->tag = SCRIPT_TAG_MATRIX;
}

// Makes the value a vector B (tag 0x18) pointing at the pooled payload v, taking a reference on
// it.
void SetScriptValueVectorB(ScriptValue* self, f32* v)
{
    (void)AddRefVectorBPayload(v);
    ReleaseScriptValuePayload(self);
    self->v = v;
    self->tag = SCRIPT_TAG_VECTOR4;
}

// Makes the value a pair (tag 0x19) pointing at the pooled payload v, taking a reference on it.
void SetScriptValuePair(ScriptValue* self, f32* v)
{
    (void)AddRefPairPayload(v);
    ReleaseScriptValuePayload(self);
    self->v = v;
    self->tag = SCRIPT_TAG_FLOAT_PAIR;
}

// Makes the value a triple (tag 0x1A) pointing at the pooled payload v, taking a reference on it.
void SetScriptValueTriple(ScriptValue* self, f32* v)
{
    (void)AddRefTriplePayload(v);
    ReleaseScriptValuePayload(self);
    self->v = v;
    self->tag = SCRIPT_TAG_FLOAT_TRIPLE;
}

// Makes the value a pointer of tag 0x20.
void SetScriptValuePointerB(ScriptValue* self, void* p)
{
    ReleaseScriptValuePayload(self);
    self->p = p;
    self->tag = SCRIPT_TAG_REF;
}

// Makes the value an int of tag 0x21.
void SetScriptValueIntC(ScriptValue* self, s32 value)
{
    ReleaseScriptValuePayload(self);
    self->tag = SCRIPT_TAG_HOST_FUNCTION;
    self->i = value;
}

// Gives the value as an int (tag 0x14) in out: copied as it is when it already is one, otherwise
// the float truncated.
ScriptValue* ConvertScriptValueToInt(ScriptValue* out, const ScriptValue* in)
{
    if (in->tag == SCRIPT_TAG_INT) {
        CopyConstructScriptValue(out, in);
    } else {
        ScriptValue converted;
        InitScriptValue(&converted);
        SetScriptValueInt(&converted, (s32)in->f);
        CopyConstructScriptValue(out, &converted);
        DestroyScriptValue(&converted, 2);
    }
    return out;
}

// Gives the value as a float (tag 0x15) in out: copied as it is when it already is one, otherwise
// the int converted.
ScriptValue* ConvertScriptValueToFloat(ScriptValue* out, const ScriptValue* in)
{
    if (in->tag == SCRIPT_TAG_FLOAT) {
        CopyConstructScriptValue(out, in);
    } else {
        ScriptValue converted;
        InitScriptValue(&converted);
        SetScriptValueFloat(&converted, (f32)in->i);
        CopyConstructScriptValue(out, &converted);
        DestroyScriptValue(&converted, 2);
    }
    return out;
}

// Reads a chain of script values (a program or data list) from a stream: each node is a tag byte
// (0xFF ends, bit 0x80 means a following node) and a payload by the tag (an int, float, bool,
// pointer, vector, matrix, four-float vector, pair, triple, or a nested chain for SCRIPT_TAG_LIST).
// Gives the first node, or null for 0xFF.
ScriptValueNode* ReadScriptValueChain(BufferedStream* stream)
{
    s32 tagByte = ReadBufferedU8(stream);
    if (tagByte == SCRIPT_STREAM_END) {
        return 0;
    }
    s32 hasNext = tagByte & SCRIPT_STREAM_HAS_NEXT;
    ScriptValueNode* node = NewScriptValueNode();
    node->tag = tagByte & SCRIPT_STREAM_TAG_MASK;
    // A stream with extras carries five more 16-bit fields per node, skipped (five calls: a
    // counted loop stays a loop and shifts the saved registers).
    if (g_scriptStreamExtras) {
        ReadBufferedU16(stream);
        ReadBufferedU16(stream);
        ReadBufferedU16(stream);
        ReadBufferedU16(stream);
        ReadBufferedU16(stream);
    }
    switch (node->tag) {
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
    // Int, float, bool and the word-sized kinds: one word.
    case SCRIPT_TAG_INT:
        SetScriptValueInt(node, ReadBufferedS32(stream));
        break;
    case SCRIPT_TAG_FLOAT:
        SetScriptValueFloat(node, ReadBufferedFloat(stream));
        break;
    case SCRIPT_TAG_BOOL:
        SetScriptValueBool(node, ReadBufferedU32(stream));
        break;
    case SCRIPT_TAG_REF:
        SetScriptValuePointerB(node, (void*)ReadBufferedU32(stream));
        break;
    case SCRIPT_TAG_POINTER:
        SetScriptValuePointer(node, (void*)ReadBufferedU32(stream));
        break;
    case SCRIPT_TAG_BUILTIN:
        SetScriptValueIntB(node, ReadBufferedU32(stream));
        break;
    // Vector A, matrix, vector B, pair and triple: their floats in a new pooled payload.
    case SCRIPT_TAG_VECTOR: {
        f32* floats = (f32*)AcquireVectorAPayload();
        for (s32 i = 0; i < 3; i++) {
            floats[i] = ReadBufferedFloat(stream);
        }
        node->tag = SCRIPT_TAG_UNSET;
        SetScriptValueVectorA(node, floats);
        break;
    }
    case SCRIPT_TAG_MATRIX: {
        f32* floats = (f32*)AcquireMatrixPayload();
        for (s32 i = 0; i < 16; i++) {
            floats[i] = ReadBufferedFloat(stream);
        }
        node->tag = SCRIPT_TAG_UNSET;
        SetScriptValueMatrix(node, floats);
        break;
    }
    case SCRIPT_TAG_VECTOR4: {
        f32* floats = (f32*)AcquireVectorBPayload();
        for (s32 i = 0; i < 3; i++) {
            floats[i] = ReadBufferedFloat(stream);
        }
        node->tag = SCRIPT_TAG_UNSET;
        SetScriptValueVectorB(node, floats);
        break;
    }
    case SCRIPT_TAG_FLOAT_PAIR: {
        f32* floats = (f32*)AcquirePairPayload();
        floats[0] = ReadBufferedFloat(stream);
        floats[1] = ReadBufferedFloat(stream);
        node->tag = SCRIPT_TAG_UNSET;
        SetScriptValuePair(node, floats);
        break;
    }
    case SCRIPT_TAG_FLOAT_TRIPLE: {
        f32* floats = (f32*)AcquireTriplePayload();
        floats[0] = ReadBufferedFloat(stream);
        floats[1] = ReadBufferedFloat(stream);
        floats[2] = ReadBufferedFloat(stream);
        node->tag = SCRIPT_TAG_UNSET;
        SetScriptValueTriple(node, floats);
        break;
    }
    // A nested chain.
    case SCRIPT_TAG_LIST:
        SetScriptValueChain(node, ReadScriptValueChain(stream));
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
// value with tag 0x22 in out.
ScriptValue* AddKeyedValue(ScriptValue* out, KeyedScriptValueList* list, s32 key, const ScriptValue* value)
{
    ScriptValue result;
    InitScriptValue(&result);
    KeyedScriptValue* node = NewKeyedValue();
    node->key = key;
    (void)AssignScriptValue(&node->value, value);
    node->next = list->head;
    list->head = node;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(out, &result);
    DestroyScriptValue(&result, 2);
    return out;
}

// Looks for key in the list and, if found, assigns value to that entry; either way it gives back
// a value with tag 0x22 in out.
ScriptValue* UpdateKeyedValue(ScriptValue* out, KeyedScriptValueList* list, s32 key, const ScriptValue* value)
{
    // Both paths end in a shared `done` label: an early return (one shared or two scoped results)
    // lets GCC merge the two tails and swap the saved registers.
    ScriptValue result;
    KeyedScriptValue* node = list->head;
    while (node != 0) {
        if (node->key == key) {
            InitScriptValue(&result);
            (void)AssignScriptValue(&node->value, value);
            SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
            CopyConstructScriptValue(out, &result);
            DestroyScriptValue(&result, 2);
            goto done;
        }
        node = node->next;
    }
    InitScriptValue(&result);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(out, &result);
    DestroyScriptValue(&result, 2);
done:
    return out;
}

// Looks for key in the list; if found, copies its value into *out when out is given, and gives 1,
// else 0.
s32 FindKeyedValue(KeyedScriptValueList* list, s32 key, ScriptValue* out)
{
    KeyedScriptValue* node = list->head;
    while (node != 0) {
        if (node->key == key) {
            if (out != 0) {
                AssignScriptValue(out, &node->value);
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

// Sets up the script value pools at startup: the mark roots, then the pools of value nodes,
// scopes, keyed values, payload records and property refs (each with the callback that cleans up
// an entry the collector frees), and the payload pools.
void InitScriptValuePools(void)
{
    ResetMarkRoots((MarkStacks*)g_markStacks);
    InitEntryPool(&g_valueNodePool, 0xC, 0x2000);
    g_valueNodePool.removeCallback = (PoolRemoveFn)DestroyScriptValueNode;
    InitEntryPool(&g_scopePool, 0x1C, 0x190);
    g_scopePool.removeCallback = (PoolRemoveFn)ReleaseScriptScope;
    InitEntryPool(&g_keyedValuePool, 0x10, 0x800);
    g_keyedValuePool.removeCallback = (PoolRemoveFn)DestroyKeyedValue;
    InitEntryPool(&g_payloadPool, 0x14, 0x800);
    InitPayloadPools();
    InitEntryPool(&g_propertyRefPool, 0xC, 0x80);
}

// Shuts down the pools InitScriptValuePools set up, in the same order, and the mark roots.
void ShutDownScriptValuePools(void)
{
    ShutDownEntryPool(&g_valueNodePool);
    ShutDownEntryPool(&g_scopePool);
    ShutDownEntryPool(&g_keyedValuePool);
    ShutDownEntryPool(&g_payloadPool);
    ShutDownPayloadPools();
    ShutDownEntryPool(&g_propertyRefPool);
    ShutDownMarkRoots((MarkStacks*)g_markStacks);
}
