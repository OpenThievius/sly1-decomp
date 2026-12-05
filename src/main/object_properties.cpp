// SPDX-License-Identifier: CC0-1.0
// The file from 0x1C1190 to 0x1C29E8 (its .rodata from 0x24D3C0, its .data from 0x2748F0): the
// script entries and object properties (their jump tables are its .rodata), and the scratchpad
// transfers with the static initialiser that builds them (ConstructScratchpadTransfers, its _GLOBAL_$I$
// ConstructScratchpadTransfersAtStartup in retail's constructor list). It ends at an exact edge. Its start is NOT proved
// by retail: the cut at 0x1C1190 follows the change of role, inside the range retail's .rodata
// allows (sound_system.cpp says why: from 0x1C10D8 to 0x1C15D8), and its two families could be
// two files. Its name is ours, after the script entries and object properties, which hold most of
// its code.
#include "common.h"
#include "sound_record.h"
#include "script_value.h"
#include "cursor_animator.h"
#include "switched_collider.h"
#include "list_iter.h"
#include "collider.h"
#include "state_graph.h"
#include "camera_positioned_object.h"
#include "world.h"
#include "attachment.h"
#include "state_walker.h"
#include "globals.h"
#include "buffered_stream.h"
#include "object_event.h"
#include "key_record.h"
#include "key_id.h"
#include "base_object.h"
#include "fpu.h"
#include "asm_func.h"
#include "point_object.h"
#include "id_linked_object.h"
#include "game_progress.h"
#include "shapes.h"
#include "property_descriptor.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "attached_set.h"
#include "active_set_solver.h"
#include "sound_level.h"
#include "spr_transfer.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/value_pools.h"
#include "functions/buffered_stream.h"
#include "dma_channel.h"
#include "script_list.h"

struct ScriptScope;
struct MarkEntry;
struct MarkStacks;

#define VA_ARG_WORD(ap, T) (*(T*)((ap += 8) - 8))

// An entry of World::scriptEntries: an expression read from the level and the scope it was evaluated in
// (0 until EvalScriptEntry evaluates it).
struct WorldScriptEntry { ScriptValueNode* expr; ScriptScope* scope; };

// A property's getter (PropertyDescriptor::getter with flags 4, or the method at that offset of
// the object's table): fills `out` with the value of `obj`.
typedef void (*PropertyGetter)(void* obj, void* out);
// A property's setter (PropertyDescriptor::putter with flags 0x20, or the method at that offset
// of the object's table): stores `value` into `obj`.
typedef void (*PropertySetter)(void* obj, s32 value);
typedef void (*PropertyPayloadSetter)(void* obj, void* payload);  // the setters of the vector, matrix, object and 0x2000 kinds take the payload's pointer

// A DMA tag of a chain (two doublewords; StartToSprChain writes the first).
struct DmaTag { u64 lo; u64 hi; };

// The payloads of script values of kind 10 and 11 (two and three words), copied word by word.
struct ScriptPair { s32 w[2]; };
struct ScriptTriple { s32 w[3]; };

extern u8 g_markStacks[];
// The tags of the two transfers' chains (8 each, read uncached).
extern DmaTag g_sprChainTagsA[8];
extern DmaTag g_sprChainTagsB[8];
extern u32 g_scriptStreamExtras;

void AddUniqueMarkRoot(MarkStacks* self, MarkEntry* value);
extern "C" s32 WaitDmaChannel(DmaChannel* ch, s32 mode, s32 timeout);
extern "C" void StartDmaChainToMemory(DmaChannel* ch);
extern "C" void StartDmaChain(DmaChannel* ch, void* tadr);
ScriptScope* NewScriptScope(void);
ScriptValue* DefineScriptVariable(ScriptValue* ret, ScriptScope* scope, s32 key, ScriptValue* value);
// Declared void on purpose, although the definition (script_machine.cpp) returns ret: as
// SetExtraObjectProperty in base_object.cpp, the original returned a ScriptValue by value, a
// call GCC 2.95 makes with no value register. Declared ScriptValue*, the call becomes a
// `call_value` setting v0 and the second scheduling pass swaps `lw a1,0(v0)` and `lw a2,4(v0)`
// in EvalScriptEntry; world.cpp's caller compiles the same either way.
void EvalScriptExpression(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptEntry(ScriptValue* self, s32 index, World* ctx);

// Transfer i's record, cleared, with its tags read uncached (0x20000000) and its first tag's
// scratchpad address: the static initialiser (ConstructScratchpadTransfers) builds the two in a temporary and
// copies each into g_sprTransfers.
static inline SprTransfer MakeSprTransfer(s32 i)
{
    SprTransfer transfer;
    FillMemory(&transfer, 0, 0x50);
    transfer.tags = (DmaTag*)((u32)(i != 0 ? g_sprChainTagsB : g_sprChainTagsA) | 0x20000000);
    transfer.base = 0x70000000 + i * 0x2000;
    return transfer;
}

// The two scratchpad transfer buffers (g_sprTransferIndex picks the current one): StartToSprChain
// sends up to 8 blocks into the scratchpad by a DMA chain, StartFromSprChain sends them back to
// memory.
SprTransfer g_sprTransfers[2] = { MakeSprTransfer(0), MakeSprTransfer(1) };
s32 g_sprTransferIndex = 0;

// Reads a world's script entry table from a stream: the count and the expression chain of each
// entry (skipping the extra blocks when the stream carries them), then makes the world's script
// scope (a collector root), defines its variable scopeVariableId as the empty list and evaluates
// each entry in turn.
void LoadScriptEntryTable(World* self, BufferedStream* stream)
{
    ScriptValue emptyList;
    ScriptValue defined;
    ScriptValue evaluated;
    s32 i = 0;
    InitScriptValue(&emptyList);
    // Each entry's expression chain; a stream with extras carries three more blocks per entry,
    // and blocks for the variables and the extra blocks after them, all skipped
    self->scriptEntryCount = ReadBufferedU32(stream);
    self->scriptEntries = AllocateFrontMemory(self->scriptEntryCount << 3);
    s32 variableCount = ReadBufferedU32(stream);
    s32 extraBlockCount = ReadBufferedU32(stream);
    for (i = 0; i < self->scriptEntryCount; i++) {
        {
            WorldScriptEntry* entry = (WorldScriptEntry*)self->scriptEntries + i;
            entry->expr = ReadScriptValueChain(stream);
            entry->scope = 0;
            if (g_scriptStreamExtras) {
                SkipBufferedBlock(stream);
                SkipBufferedBlock(stream);
                SkipBufferedBlock(stream);
            }
        }
    }
    if (g_scriptStreamExtras) {
        if (variableCount > 0) { s32 k = variableCount; do SkipBufferedBlock(stream); while (--k); }
        if (extraBlockCount > 0) { s32 k = extraBlockCount; do SkipBufferedBlock(stream); while (--k); }
    }
    // The world's script scope, kept from collection, with its variable defined as the empty list
    ScriptScope* scope = NewScriptScope();
    i = 0;
    self->scriptScope = scope;
    AddUniqueMarkRoot((MarkStacks*)g_markStacks, (MarkEntry*)scope);
    self->scopeVariableId = variableCount;
    SetScriptValueTag(&emptyList, 0);
    DefineScriptVariable(&defined, (ScriptScope*)self->scriptScope, self->scopeVariableId, &emptyList);
    DestroyScriptValue(&defined, 2);
    // Evaluate every entry once
    if (self->scriptEntryCount > 0) {
        do {
            InitScriptValue(&defined);
            EvalScriptEntry(&evaluated, i, self);
            i++;
            AssignScriptValue(&defined, &evaluated);
            DestroyScriptValue(&evaluated, 2);
            DestroyScriptValue(&defined, 2);
        } while (i < self->scriptEntryCount);
    }
    DestroyScriptValue(&emptyList, 2);
}

// Gives the scope of script entry index in the world (null for -1), marking it as a root to keep.
ScriptScope* GetScriptEntryScope(s32 index, World* self)
{
    if (index == -1) {
        return 0;
    } else {
        WorldScriptEntry* entry = (WorldScriptEntry*)((index << 3) + (u32)self->scriptEntries);
        ScriptScope* scope = entry->scope;
        if (scope != 0) AddUniqueMarkRoot((MarkStacks*)g_markStacks, (MarkEntry*)scope);
        return scope;
    }
}

// Runs script entry index of a world once: when the entry has an expression and no scope yet, makes
// it a scope and evaluates the expression in it. Gives back the empty result (tag 0x22) either way.
ScriptValue* EvalScriptEntry(ScriptValue* self, s32 index, World* ctx)
{
    s32 off = index << 3;
    ScriptValue result;
    WorldScriptEntry* entry;
    InitScriptValue(&result);
    entry = (WorldScriptEntry*)(off + (s32)ctx->scriptEntries);
    if (entry->expr != 0 && entry->scope == 0) {
        ScriptValue value;
        ((WorldScriptEntry*)(off + (s32)ctx->scriptEntries))->scope = NewScriptScope();
        EvalScriptExpression(&value, ((WorldScriptEntry*)(off + (s32)ctx->scriptEntries))->expr, ((WorldScriptEntry*)(off + (s32)ctx->scriptEntries))->scope);
        AssignScriptValue(&result, &value);
        DestroyScriptValue(&value, 2);
    }
    SetScriptValueTag(&result, 0x22);
    CopyConstructScriptValue(self, &result);
    DestroyScriptValue(&result, 2);
    return self;
}

// Binary search of the property list of the object's class for key; null if absent.
PropertyDescriptor* FindPropertyDescriptor(BaseObject* self, s32 key)
{
    const PropertyList* entry = &g_classPropertyLists.lists[self->desc->id];
    s32 lo = 0;
    s32 hi = entry->count - 1;
    const PropertyEntry* items = entry->entries;

    while (lo <= hi) {
        s32 mid = (lo + hi) >> 1;
        s32 k = items[mid].id;
        if (k == key) {
            return items[mid].prop;
        }
        if (key < k) {
            hi = mid - 1;
        } else {
            lo = mid + 1;
        }
    }
    return 0;
}

// Builds a script value holding a list that the callback fills (it gets the builder, with the given
// type); an empty list becomes the tag value 0.
ScriptValue* BuildScriptListFromCallback(ScriptValue* self, void* ctx, s32 type, PropertyGetter cb)
{
    ScriptValue result;
    ScriptListBuilder builder;
    InitScriptValue(&result);
    builder.type = type;
    builder.head = 0;
    builder.tail = 0;
    cb(ctx, &builder);
    if (builder.head != 0) {
        SetScriptValueChain(&result, builder.head);
    } else {
        SetScriptValueTag(&result, 0);
    }
    CopyConstructScriptValue(self, &result);
    DestroyScriptValue(&result, 2);
    return self;
}

// Reads an object's property into a script value: by the descriptor's flags it is a callable
// reference to the property's function (flag 1), a field read directly at an offset, or the result
// of a getter method or function, converted by the property's type (int, float, bool, vector,
// matrix, four-float vector, pair, triple, pointer, or a list from a callback).
ScriptValue* ReadPropertyValue(ScriptValue* out, void* base, PropertyDescriptor* desc)
{
    ScriptValue result;
    ScriptValue list;
    s32 intResult, boolResult, flagsResult, pointerResult;
    f32 floatResult;
    char* field;
    PropertyGetter fn;
    InitScriptValue(&result);
    // Flag 1: a callable reference to the property's method, with the object and the argument
    // count
    if (desc->flags & 1) {
        sptr* payload = (sptr*)TakeZeroedPoolEntry();
        payload[0] = (sptr)base;
        payload[1] = desc->method;
        payload[2] = desc->argCount;
        SetScriptValueIntC(&result, (s32)payload);
    } else if (desc->flags & 2) {
        // Flag 2: a field at an offset, in the object or in the object the target function gives
        if (desc->flags & 0x1000) {
            field = (char*)desc->target(base, 0) + desc->getter;
        } else {
            field = (char*)base + desc->getter;
        }
        switch (desc->type) {
        // The integer types
        case 5: case 6: case 7: case 8:
        case 14: case 15: case 16: case 17:
            SetScriptValueInt(&result, *(s32*)field);
            break;
        case 1:
            SetScriptValueFloat(&result, *(f32*)field);
            break;
        case 0:
            SetScriptValueBool(&result, *(s32*)field);
            break;
        case 2: {
            Quad16* payload = (Quad16*)AcquireVectorAPayload();
            *payload = *(Quad16*)field;
            SetScriptValueVectorA(&result, (f32*)payload);
            break;
        }
        case 4: {
            void* payload = AcquireMatrixPayload();
            CopyRotationMatrix((Quad16*)payload, (const Quad16*)field);
            SetScriptValueMatrix(&result, (f32*)payload);
            break;
        }
        case 9: {
            Quad16* payload = (Quad16*)AcquireVectorBPayload();
            *payload = *(Quad16*)field;
            SetScriptValueVectorB(&result, (f32*)payload);
            break;
        }
        case 10: {
            ScriptPair* payload = (ScriptPair*)AcquirePairPayload();
            *payload = *(ScriptPair*)field;
            SetScriptValuePair(&result, (f32*)payload);
            break;
        }
        case 11: {
            ScriptTriple* payload = (ScriptTriple*)AcquireTriplePayload();
            *payload = *(ScriptTriple*)field;
            SetScriptValueTriple(&result, (f32*)payload);
            break;
        }
        // Type 13 has no value
        case 13:
            break;
        // Flags (0x1000) are read as integers, pointers (0x2000) as pointers
        default:
            if (desc->type & 0x1000) {
                SetScriptValueInt(&result, *(s32*)field);
            } else if (desc->type & 0x2000) {
                SetScriptValuePointerB(&result, (void*)*(s32*)field);
            }
            break;
        }
    } else {
        // Otherwise the getter writes the value: a function (flag 4) or a method slot of the
        // object
        if (desc->flags & 0x1000) {
            field = (char*)desc->target(base, 0);
        } else {
            field = (char*)base;
        }
        if (desc->flags & 4) {
            fn = (PropertyGetter)desc->getter;
        } else {
            fn = *(PropertyGetter*)(*(char**)base + desc->getter);
        }
        switch (desc->type) {
        case 5: case 6: case 7: case 8:
        case 14: case 15: case 16: case 17:
            fn(field, &intResult);
            SetScriptValueInt(&result, intResult);
            break;
        case 1:
            fn(field, &floatResult);
            SetScriptValueFloat(&result, floatResult);
            break;
        case 0:
            fn(field, &boolResult);
            SetScriptValueBool(&result, boolResult);
            break;
        case 2: {
            void* payload = AcquireVectorAPayload();
            fn(field, payload);
            SetScriptValueVectorA(&result, (f32*)payload);
            break;
        }
        case 4: {
            void* payload = AcquireMatrixPayload();
            fn(field, payload);
            ResetMatrixHomogeneous((HomogeneousMatrix*)payload);
            SetScriptValueMatrix(&result, (f32*)payload);
            break;
        }
        case 9: {
            void* payload = AcquireVectorBPayload();
            fn(field, payload);
            SetScriptValueVectorB(&result, (f32*)payload);
            break;
        }
        case 10: {
            void* payload = AcquirePairPayload();
            fn(field, payload);
            SetScriptValuePair(&result, (f32*)payload);
            break;
        }
        case 11: {
            void* payload = AcquireTriplePayload();
            fn(field, payload);
            SetScriptValueTriple(&result, (f32*)payload);
            break;
        }
        case 13:
            break;
        default:
            // A negative type is a list the getter fills
            if (desc->type < 0) {
                BuildScriptListFromCallback(&list, base, desc->type & 0x7fffffff, fn);
                AssignScriptValue(&result, &list);
                DestroyScriptValue(&list, 2);
            } else if (desc->type & 0x1000) {
                fn(field, &flagsResult);
                SetScriptValueInt(&result, flagsResult);
            } else if (desc->type & 0x2000) {
                fn(field, &pointerResult);
                SetScriptValuePointerB(&result, (void*)pointerResult);
            }
            break;
        }
    }
    CopyConstructScriptValue(out, &result);
    DestroyScriptValue(&result, 2);
    return out;
}

// Converts value as a property of the builder's type and appends it, as a new node, to the list.
s32 AppendPropertyToScriptList(ScriptListBuilder* self, void* value)
{
    PropertyDescriptor desc;
    ScriptValue converted;
    FillMemory(&desc, 0, 0x20);
    desc.flags = 2;
    desc.type = self->type;
    desc.getter = 0;
    ScriptValueNode* node = NewScriptValueNode();
    // retail schedules this call as one whose result is unused, as a call of a function giving
    // nothing back
    ((void (*)(ScriptValue*, void*, PropertyDescriptor*))ReadPropertyValue)(&converted, value, &desc);
    AssignScriptValue(node, &converted);
    DestroyScriptValue(&converted, 2);
    if (self->head != 0) {
        self->tail->next = node;
    } else {
        self->head = node;
    }
    self->tail = node;
    return 1;
}

// Whether the value at val, read as the filter's property type (float, bool, int-like or pointer),
// equals any element of the script list in the filter; no list, or a type that cannot be compared
// (vectors, matrices and the like), gives 0.
s32 ScriptListContainsValue(ScriptValueFilter* filter, void* val)
{
    ScriptValue probe;
    ScriptValueNode* node;
    InitScriptValue(&probe);
    node = filter->list;
    if (node) {
        // The value as a script value of the filter's type; the payload types cannot be compared
        switch (filter->type) {
        case 1:
            SetScriptValueFloat(&probe, *(f32*)val);
            break;
        case 0:
            SetScriptValueBool(&probe, *(s32*)val);
            break;
        case 2: case 4: case 9: case 10: case 11: case 13:
            break;
        default:
            if (filter->type & 0x1000) {
        case 5: case 6: case 7: case 8:
        case 14: case 15: case 16: case 17:
                SetScriptValueInt(&probe, *(s32*)val);
            } else if (filter->type & 0x2000) {
                SetScriptValuePointerB(&probe, *(void**)val);
            }
            break;
        }
        // Look for it in the list
        while (node) {
            if (AreScriptValuesEqual(node, &probe)) {
                DestroyScriptValue(&probe, 2);
                return 1;
            }
            node = node->next;
        }
    }
    DestroyScriptValue(&probe, 2);
    return 0;
}

// Stores n script values into the memory at the pointers dsts, each by its kind from kinds: an int
// or a float is converted from the other number type if need be, a matrix, vector, pair or triple
// is copied from its payload, and bool and pointer kinds store the value's word. Gives back the
// empty result.
ScriptValue* StoreScriptArguments(ScriptValue* out, s32 n, ScriptValue* args, const u32* kinds, void** dsts)
{
    ScriptValue arg;
    ScriptValue converted;
    ScriptValue intValue;
    ScriptValue floatValue;
    s32 i;
    InitScriptValue(&arg);
    for (i = 0; i < n; i++) {
        AssignScriptValue(&arg, args + i);
        u32 kind = kinds[i];
        void* dst = dsts[i];
        switch (kind) {
        // The integer types, converted unless the value is already an integer (tag 0x14)
        case 5: case 6: case 7: case 8:
        case 14: case 15: case 16: case 17:
        case 20:
            if (arg.tag == 0x14) {
                goto store;
            }
            InitScriptValue(&converted);
            ConvertScriptValueToInt(&intValue, &arg);
            AssignScriptValue(&converted, &intValue);
            DestroyScriptValue(&intValue, 2);
            *(s32*)dst = converted.i;
            DestroyScriptValue(&converted, 2);
            break;
        // A float, converted unless the value is already one (tag 0x15)
        case 1:
            if (arg.tag == 0x15) {
                *(f32*)dst = arg.f;
            } else {
                InitScriptValue(&converted);
                ConvertScriptValueToFloat(&floatValue, &arg);
                AssignScriptValue(&converted, &floatValue);
                DestroyScriptValue(&floatValue, 2);
                *(f32*)dst = converted.f;
                DestroyScriptValue(&converted, 2);
            }
            break;
        // The payload types copy their payload
        case 4:
            *(Mat3*)dst = *(Mat3*)arg.p;
            break;
        case 2:
        case 9:
            *(Quad16*)dst = *(Quad16*)arg.p;
            break;
        case 10:
            *(ScriptPair*)dst = *(ScriptPair*)arg.p;
            break;
        case 11:
            *(ScriptTriple*)dst = *(ScriptTriple*)arg.p;
            break;
        // Flags (0x1000) and pointers (0x2000) store the value's word, as bool does
        default:
            if (kind & 0x1000) {
                goto store;
            }
            if (kind & 0x2000) {
                goto store;
            }
            break;
        case 0:
        store:
            *(s32*)dst = arg.i;
            break;
        case 13:
            break;
        }
    }
    SetScriptValueTag(&arg, 0x22);
    CopyConstructScriptValue(out, &arg);
    DestroyScriptValue(&arg, 2);
    return out;
}

// Builds a script value holding a list from n pairs: each value is converted as a property of the
// type given in keys[i] and appended. An empty list becomes the tag value 0.
ScriptValue* BuildScriptListFromPairs(ScriptValue* self, s32 n, s32* keys, sptr* vals)
{
    ScriptValue result;
    ScriptListBuilder list;
    InitScriptValue(&result);
    list.head = 0;
    list.tail = 0;
    for (s32 i = 0; i < n; i++) {
        list.type = keys[i];
        AppendPropertyToScriptList(&list, (void*)vals[i]);
    }
    if (list.head) {
        SetScriptValueChain(&result, list.head);
    } else {
        SetScriptValueTag(&result, 0);
    }
    CopyConstructScriptValue(self, &result);
    DestroyScriptValue(&result, 2);
    return self;
}

// Writes a script value into an object's property by the descriptor: stored directly into the field
// at an offset (StoreScriptArguments) or passed to the setter method or function, converted to the
// property's type (ints and floats are converted from the other number type; the other types pass
// the value's payload). Gives back the empty result (tag 0x22).
ScriptValue* WritePropertyValue(ScriptValue* out, void* base, PropertyDescriptor* desc, ScriptValue* val)
{
    ScriptValue result;
    ScriptValue converted;
    ScriptValue intValue;
    ScriptValue floatValue;
    void* dst[1];
    PropertySetter fn;
    void* target;
    InitScriptValue(&result);
    result.tag = 0x22;
    // Flag 0x10: store into the field at an offset, in the object or in the object the target
    // function gives
    if (desc->flags & 0x10) {
        if (desc->flags & 0x1000) {
            dst[0] = (char*)desc->target(base, 1) + desc->putter;
        } else {
            dst[0] = (char*)base + desc->putter;
        }
        StoreScriptArguments(&converted, 1, val, (const u32*)desc, dst);
        AssignScriptValue(&result, &converted);
        DestroyScriptValue(&converted, 2);
    } else {
        // Otherwise call the setter, a function (flag 0x20) or a method slot of the object, with
        // the value converted to the property's type
        target = (desc->flags & 0x1000) ? desc->target(base, 1) : base;
        fn = (desc->flags & 0x20) ? (PropertySetter)desc->putter
                               : *(PropertySetter*)(*(char**)base + desc->putter);
        switch (desc->type) {
        case 5: case 6: case 7: case 8:
        case 14: case 15: case 16: case 17: {
            s32 v;
            if (val->tag == 0x14) {
                v = val->i;
            } else {
                InitScriptValue(&converted);
                ConvertScriptValueToInt(&intValue, val);
                AssignScriptValue(&converted, &intValue);
                DestroyScriptValue(&intValue, 2);
                v = converted.i;
                DestroyScriptValue(&converted, 2);
            }
            fn(target, v);
            break;
        }
        case 1: {
            f32 f;
            if (val->tag == 0x15) {
                f = val->f;
            } else {
                InitScriptValue(&converted);
                ConvertScriptValueToFloat(&floatValue, val);
                AssignScriptValue(&converted, &floatValue);
                DestroyScriptValue(&floatValue, 2);
                f = converted.f;
                DestroyScriptValue(&converted, 2);
            }
            ((void (*)(void*, f32))fn)(target, f);
            break;
        }
        case 0:
            fn(target, val->i);
            break;
        // The payload types pass their payload
        case 2:
            ((PropertyPayloadSetter)fn)(target, val->p);
            break;
        case 4:
            ((PropertyPayloadSetter)fn)(target, val->p);
            break;
        case 9:
            ((PropertyPayloadSetter)fn)(target, val->p);
            break;
        case 10:
            ((PropertyPayloadSetter)fn)(target, val->p);
            break;
        case 11:
            ((PropertyPayloadSetter)fn)(target, val->p);
            break;
        case 13:
            break;
        default:
            if (desc->type & 0x1000) {
                fn(target, val->i);
            } else if (desc->type & 0x2000) {
                ((PropertyPayloadSetter)fn)(target, val->p);
            }
            break;
        }
    }
    CopyConstructScriptValue(out, &result);
    DestroyScriptValue(&result, 2);
    return out;
}

// Reads property id of the object into self: the descriptor's value for ids under 0x495, and for
// higher ids the object's keyed (extra) list.
ScriptValue* GetObjectProperty(ScriptValue* self, BaseObject* object, s32 id)
{
    if (id < 0x495) {
        PropertyDescriptor* desc = FindPropertyDescriptor(object, id);
        ReadPropertyValue(self, object, desc);
    } else {
        ScriptValue value;
        InitScriptValue(&value);
        FindKeyedValue((KeyedScriptValueList*)object->keyedList, id, &value);
        CopyConstructScriptValue(self, &value);
        DestroyScriptValue(&value, 2);
    }
    return self;
}

// Writes property key of the object: through its descriptor for ids under 0x495, else into the
// object's keyed list.
ScriptValue* UpdateObjectProperty(ScriptValue* self, BaseObject* object, s32 key, ScriptValue* value)
{
    if (key < 0x495) {
        PropertyDescriptor* desc = FindPropertyDescriptor(object, key);
        WritePropertyValue(self, object, desc, value);
    } else {
        UpdateKeyedValue(self, (KeyedScriptValueList*)object->keyedList, key, value);
    }
    return self;
}

// Adds a keyed (extra) property to the object, creating the list first if needed.
ScriptValue* AddObjectProperty(ScriptValue* self, BaseObject* object, s32 key, ScriptValue* value)
{
    EnsureKeyedList(object);
    AddKeyedValue(self, (KeyedScriptValueList*)object->keyedList, key, value);
    return self;
}

// Sets an extra (keyed) property of the object, adding it when the key is not there yet.
ScriptValue* SetExtraObjectProperty(ScriptValue* self, BaseObject* object, s32 key, ScriptValue* value)
{
    EnsureKeyedList(object);
    if (FindKeyedValue((KeyedScriptValueList*)object->keyedList, key, 0)) UpdateKeyedValue(self, (KeyedScriptValueList*)object->keyedList, key, value);
    else AddKeyedValue(self, (KeyedScriptValueList*)object->keyedList, key, value);
    return self;
}

// Collects count variadic arguments (8 bytes each) from the register-saved list and stores them as
// script arguments by kind.
ScriptValue* StoreScriptArgumentsVa(ScriptValue* ret, s32 count, ScriptValue* args, const void* kinds, ...)
{
    void* values[32];
    void* ap = (char*)__builtin_next_arg(kinds) - 32;
    if (count > 0) {
        void** dst = values;
        s32 i = count;
        do {
            ap = (char*)ap + 8;
            *dst = *(void**)((char*)ap - 8);
            dst++;
            i--;
        } while (i != 0);
    }
    StoreScriptArguments(ret, count, args, (const u32*)kinds, values);
    return ret;
}

// Starts a DMA chain from main memory into the scratchpad for the (size, address) pairs given as
// arguments (a zero size ends them): lays the buffers out one after another from the transfer's
// base, 16-byte aligned, each with a tag, waits for an earlier copy out of the scratchpad to finish
// and starts the channel.
void StartToSprChain(s32 size, ...)
{
    char* ap;
    SprTransfer* transfer = &g_sprTransfers[1 - g_sprTransferIndex];
    s32 n = 0;
    ap = (char*)__builtin_next_arg(size) - (8 - __builtin_args_info(0)) * 8;
    u32 addr = transfer->base;
    // Wait until this buffer's last copy out of the scratchpad is done
    if (transfer->state == 3) {
        WaitDmaChannel(g_fromSprChannel, 0, 0);
    }
    transfer->state = 1;
    s32 data = VA_ARG_WORD(ap, s32);
    // Each block, 16-byte aligned after a quadword for its tag: a REF tag to its source, REFE
    // for the last
    if (size != 0) {
        do {
            s32 nsize = VA_ARG_WORD(ap, s32);
            size = (size + 15) & ~15;
            addr += 16;
            transfer->sizes[n] = size;
            transfer->addrs[n] = addr;
            addr += size;
            s32 ndata = VA_ARG_WORD(ap, s32);
            if (data != 0) {
                transfer->tags[n].lo = (u64)(size >> 4) | ((u64)(ndata != 0 ? 3 : 0) << 28) | ((u64)data << 32);
            }
            data = ndata;
            size = nsize;
            n++;
        } while (size != 0);
    }
    transfer->count = n;
    // Send the chain into the scratchpad at the buffer's base
    DmaChannel* channel = g_toSprChannel;
    channel->chcr |= 0x40;
    channel->sadr = (transfer->base & 0x0FFFFFFF) | 0x80000000;
    StartDmaChain(channel, (void*)((u32)transfer->tags & 0x0FFFFFFF));
}

// Starts a DMA chain from the scratchpad back to main memory for the buffers given as the arguments
// (zero ends them): fills the tags of the transfer last prepared (StartToSprChain) with the
// destination addresses, the last one ending the chain, and starts the channel; the other transfer
// buffer is then marked free if it was being copied.
void StartFromSprChain(void* first, ...)
{
    s32 dsts[8];
    SprTransfer* transfer = &g_sprTransfers[g_sprTransferIndex];
    s32 n = 0;
    s32 dst = (s32)first;
    transfer->state = 3;
    WaitDmaChannel(g_fromSprChannel, 0, 0);
    // The destination addresses, up to the 0 that ends them
    void* ap = (char*)__builtin_next_arg(first) - 56;
    while (dst) {
        dsts[n] = dst;
        ap = (char*)ap + 8;
        dst = *(s32*)((char*)ap - 8);
        n++;
    }
    // The last blocks laid out go back to them: a CNT tag before each in the scratchpad, END
    // for the last
    s32 i = 0;
    n = transfer->count - n;
    while (n < transfer->count - 1) {
        *(u64*)(transfer->addrs[n] - 0x10) = ((transfer->sizes[n] >> 4) | 0x10000000) | ((u64)dsts[i] << 32);
        n++;
        i++;
    }
    DmaChannel* channel = g_fromSprChannel;
    *(u64*)(transfer->addrs[n] - 0x10) = ((transfer->sizes[n] >> 4) | 0x70000000) | ((u64)dsts[i] << 32);
    // Start the copy out of the scratchpad; the other buffer, if it was being copied out, is
    // free
    channel->chcr &= ~0x40;
    channel->sadr = (transfer->base & 0xFFFFFFF) + 0x80000000;
    StartDmaChainToMemory(channel);
    transfer = &g_sprTransfers[1 - g_sprTransferIndex];
    if (transfer->state == 3) transfer->state = 0;
}

LINKER_REMNANT(func_001C27A8);
