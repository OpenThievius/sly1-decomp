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
#include "ee_registers.h"
#include "packet_writer.h"

struct ScriptScope;
struct MarkEntry;
struct MarkStacks;

// Takes the next argument word from a variadic list (each argument has an 8-byte slot).
#define VA_ARG_WORD(ap, T) (*(T*)((ap += 8) - 8))

// Property ids from this one up are not in the descriptor registry: they are the object's keyed
// (extra) properties.
#define PROPERTY_EXTRA_ID_FIRST 0x495

// PropertyDescriptor::target's second argument: the object is wanted for a read or a write
// [inference: ReadPropertyValue passes 0, WritePropertyValue 1].
#define PROPERTY_TARGET_READ 0
#define PROPERTY_TARGET_WRITE 1

// The case labels of the integer property types (ScriptArgKind): ARG_INT, ARG_ID, ARG_CLASS_KIND,
// ARG_SOUND_ID, ARG_LEVEL and the unnamed 8, 16 and 17, all read and written as an int.
#define CASE_INT_ARG_KINDS \
    case ARG_INT: case ARG_ID: case ARG_CLASS_KIND: case 8: \
    case ARG_SOUND_ID: case ARG_LEVEL: case 16: case 17

// The scratchpad transfers' chains: at most this many blocks each.
#define SPR_TRANSFER_MAX_BLOCKS 8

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

// The payloads of script values of kinds ARG_PAIR and ARG_TRIPLE (two and three words), copied
// word by word.
struct ScriptPair { s32 w[2]; };
struct ScriptTriple { s32 w[3]; };

extern u8 g_markStacks[];
// The tags of the two transfers' chains (one per block, read uncached).
extern DmaTag g_sprChainTagsA[SPR_TRANSFER_MAX_BLOCKS];
extern DmaTag g_sprChainTagsB[SPR_TRANSFER_MAX_BLOCKS];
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

// Transfer index's record, cleared, with its tags read uncached and its first tag's scratchpad
// address (each transfer has half the scratchpad): the static initialiser
// (ConstructScratchpadTransfers) builds the two in a temporary and copies each into g_sprTransfers.
static inline SprTransfer MakeSprTransfer(s32 index)
{
    SprTransfer transfer;
    FillMemory(&transfer, 0, sizeof(SprTransfer));
    transfer.tags = (DmaTag*)((u32)(index != 0 ? g_sprChainTagsB : g_sprChainTagsA) | EE_UNCACHED);
    transfer.base = EE_SCRATCHPAD + index * SPR_BUFFER_SIZE;
    return transfer;
}

// The two scratchpad transfer buffers (g_sprTransferIndex picks the current one): StartToSprChain
// sends up to 8 blocks into the scratchpad by a DMA chain, StartFromSprChain sends them back to
// memory.
SprTransfer g_sprTransfers[2] = { MakeSprTransfer(0), MakeSprTransfer(1) };
s32 g_sprTransferIndex = 0;

// Script entry index of the world (retail adds the entry's offset to the table's address, in that
// order; `table + index` adds them the other way round).
static inline WorldScriptEntry* WorldScriptEntryAt(World* world, s32 index)
{
    return (WorldScriptEntry*)((index << 3) + (s32)world->scriptEntries);
}

// Reads a world's script entry table from a stream while the world loads: the count and the
// expression chain of each entry (skipping the extra blocks when the stream carries them), then
// makes the world's script scope (a collector root), defines its variable scopeVariableId as the
// empty list and evaluates each entry in turn.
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
        // indexed as an array here: WorldScriptEntryAt's offset-first sum allocates differently
        WorldScriptEntry* entry = (WorldScriptEntry*)self->scriptEntries + i;
        entry->expr = ReadScriptValueChain(stream);
        entry->scope = 0;
        if (g_scriptStreamExtras) {
            SkipBufferedBlock(stream);
            SkipBufferedBlock(stream);
            SkipBufferedBlock(stream);
        }
    }
    if (g_scriptStreamExtras) {
        if (variableCount > 0) {
            s32 left = variableCount;
            do SkipBufferedBlock(stream); while (--left);
        }
        if (extraBlockCount > 0) {
            s32 left = extraBlockCount;
            do SkipBufferedBlock(stream); while (--left);
        }
    }
    // The world's script scope, kept from collection, with its variable defined as the empty list
    ScriptScope* scope = NewScriptScope();
    i = 0;
    self->scriptScope = scope;
    AddUniqueMarkRoot((MarkStacks*)g_markStacks, (MarkEntry*)scope);
    self->scopeVariableId = variableCount;
    SetScriptValueTag(&emptyList, SCRIPT_TAG_EMPTY_LIST);
    DefineScriptVariable(&defined, (ScriptScope*)self->scriptScope, self->scopeVariableId, &emptyList);
    DestroyScriptValue(&defined, SCRIPT_VALUE_LOCAL);
    // Evaluate every entry once
    if (self->scriptEntryCount > 0) {
        do {
            InitScriptValue(&defined);
            EvalScriptEntry(&evaluated, i, self);
            i++;
            AssignScriptValue(&defined, &evaluated);
            DestroyScriptValue(&evaluated, SCRIPT_VALUE_LOCAL);
            DestroyScriptValue(&defined, SCRIPT_VALUE_LOCAL);
        } while (i < self->scriptEntryCount);
    }
    DestroyScriptValue(&emptyList, SCRIPT_VALUE_LOCAL);
}

// Gives the scope of script entry index in the world (null for -1), marking it as a root to keep.
ScriptScope* GetScriptEntryScope(s32 index, World* self)
{
    if (index == -1) {
        return 0;
    } else {
        ScriptScope* scope = WorldScriptEntryAt(self, index)->scope;
        if (scope != 0) AddUniqueMarkRoot((MarkStacks*)g_markStacks, (MarkEntry*)scope);
        return scope;
    }
}

// Runs script entry index of a world once: when the entry has an expression and no scope yet, makes
// it a scope and evaluates the expression in it. Gives back SCRIPT_TAG_NOTHING either way.
ScriptValue* EvalScriptEntry(ScriptValue* self, s32 index, World* ctx)
{
    ScriptValue result;
    InitScriptValue(&result);
    WorldScriptEntry* entry = WorldScriptEntryAt(ctx, index);
    if (entry->expr != 0 && entry->scope == 0) {
        ScriptValue value;
        // the entry is looked up again after the call, as retail reloads the table's address
        ScriptScope* scope = NewScriptScope();
        WorldScriptEntryAt(ctx, index)->scope = scope;
        entry = WorldScriptEntryAt(ctx, index);
        EvalScriptExpression(&value, entry->expr, entry->scope);
        AssignScriptValue(&result, &value);
        DestroyScriptValue(&value, SCRIPT_VALUE_LOCAL);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(self, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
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
        s32 midId = items[mid].id;
        if (midId == key) {
            return items[mid].prop;
        }
        if (key < midId) {
            hi = mid - 1;
        } else {
            lo = mid + 1;
        }
    }
    return 0;
}

// Builds a script value holding a list that the callback fills (it gets the builder, with the given
// type); an empty list becomes SCRIPT_TAG_EMPTY_LIST.
ScriptValue* BuildScriptListFromCallback(ScriptValue* self, void* ctx, s32 type, PropertyGetter fill)
{
    ScriptValue result;
    ScriptListBuilder builder;
    InitScriptValue(&result);
    builder.type = type;
    builder.head = 0;
    builder.tail = 0;
    fill(ctx, &builder);
    if (builder.head != 0) {
        SetScriptValueChain(&result, builder.head);
    } else {
        SetScriptValueTag(&result, SCRIPT_TAG_EMPTY_LIST);
    }
    CopyConstructScriptValue(self, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return self;
}

// Reads an object's property into a script value (GetObjectProperty, and AppendPropertyToScriptList
// for list elements): by the descriptor's flags it is a callable reference to the property's
// method (PROP_CALLABLE), a field read directly at an offset (PROP_GET_FIELD), or the result of a
// getter method or function, converted by the property's type (int, float, bool, vector, matrix,
// pair, triple, word, object pointer, or a list the getter fills).
ScriptValue* ReadPropertyValue(ScriptValue* out, void* base, PropertyDescriptor* desc)
{
    ScriptValue result;
    ScriptValue list;
    s32 intResult, boolResult, wordResult, pointerResult;
    f32 floatResult;
    char* source;           // the field's address, or the object the getter is called on
    PropertyGetter getter;
    InitScriptValue(&result);
    // A callable reference to the property's method, with the object and the argument count
    if (desc->flags & PROP_CALLABLE) {
        sptr* payload = (sptr*)TakeZeroedPoolEntry();
        payload[0] = (sptr)base;
        payload[1] = desc->method;
        payload[2] = desc->argCount;
        SetScriptValueIntC(&result, (s32)payload);
    } else if (desc->flags & PROP_GET_FIELD) {
        // A field at an offset, in the object or in the object the target function gives
        if (desc->flags & PROP_IN_TARGET) {
            source = (char*)desc->target(base, PROPERTY_TARGET_READ) + desc->getter;
        } else {
            source = (char*)base + desc->getter;
        }
        switch (desc->type) {
        CASE_INT_ARG_KINDS:
            SetScriptValueInt(&result, *(s32*)source);
            break;
        case ARG_FLOAT:
            SetScriptValueFloat(&result, *(f32*)source);
            break;
        case ARG_BOOL:
            SetScriptValueBool(&result, *(s32*)source);
            break;
        case ARG_VECTOR_A: {
            Quad16* payload = (Quad16*)AcquireVectorAPayload();
            *payload = *(Quad16*)source;
            SetScriptValueVectorA(&result, (f32*)payload);
            break;
        }
        case ARG_MATRIX: {
            void* payload = AcquireMatrixPayload();
            CopyRotationMatrix((Quad16*)payload, (const Quad16*)source);
            SetScriptValueMatrix(&result, (f32*)payload);
            break;
        }
        case ARG_VECTOR_B: {
            Quad16* payload = (Quad16*)AcquireVectorBPayload();
            *payload = *(Quad16*)source;
            SetScriptValueVectorB(&result, (f32*)payload);
            break;
        }
        case ARG_PAIR: {
            ScriptPair* payload = (ScriptPair*)AcquirePairPayload();
            *payload = *(ScriptPair*)source;
            SetScriptValuePair(&result, (f32*)payload);
            break;
        }
        case ARG_TRIPLE: {
            ScriptTriple* payload = (ScriptTriple*)AcquireTriplePayload();
            *payload = *(ScriptTriple*)source;
            SetScriptValueTriple(&result, (f32*)payload);
            break;
        }
        case ARG_NONE:
            break;
        // Words are read as integers, object pointers as pointers
        default:
            if (desc->type & ARG_WORD) {
                SetScriptValueInt(&result, *(s32*)source);
            } else if (desc->type & ARG_OBJECT) {
                SetScriptValuePointerB(&result, (void*)*(s32*)source);
            }
            break;
        }
    } else {
        // Otherwise the getter writes the value: a function (PROP_GET_FUNCTION) or a method slot
        // of the object, called on the object or on the one the target function gives
        if (desc->flags & PROP_IN_TARGET) {
            source = (char*)desc->target(base, PROPERTY_TARGET_READ);
        } else {
            source = (char*)base;
        }
        if (desc->flags & PROP_GET_FUNCTION) {
            getter = (PropertyGetter)desc->getter;
        } else {
            getter = *(PropertyGetter*)(*(char**)base + desc->getter);
        }
        switch (desc->type) {
        CASE_INT_ARG_KINDS:
            getter(source, &intResult);
            SetScriptValueInt(&result, intResult);
            break;
        case ARG_FLOAT:
            getter(source, &floatResult);
            SetScriptValueFloat(&result, floatResult);
            break;
        case ARG_BOOL:
            getter(source, &boolResult);
            SetScriptValueBool(&result, boolResult);
            break;
        case ARG_VECTOR_A: {
            void* payload = AcquireVectorAPayload();
            getter(source, payload);
            SetScriptValueVectorA(&result, (f32*)payload);
            break;
        }
        case ARG_MATRIX: {
            void* payload = AcquireMatrixPayload();
            getter(source, payload);
            ResetMatrixHomogeneous((HomogeneousMatrix*)payload);
            SetScriptValueMatrix(&result, (f32*)payload);
            break;
        }
        case ARG_VECTOR_B: {
            void* payload = AcquireVectorBPayload();
            getter(source, payload);
            SetScriptValueVectorB(&result, (f32*)payload);
            break;
        }
        case ARG_PAIR: {
            void* payload = AcquirePairPayload();
            getter(source, payload);
            SetScriptValuePair(&result, (f32*)payload);
            break;
        }
        case ARG_TRIPLE: {
            void* payload = AcquireTriplePayload();
            getter(source, payload);
            SetScriptValueTriple(&result, (f32*)payload);
            break;
        }
        case ARG_NONE:
            break;
        default:
            // A list kind (sign bit set) is a list the getter fills, from the object itself
            if (desc->type < 0) {
                BuildScriptListFromCallback(&list, base, desc->type & ~ARG_LIST, getter);
                AssignScriptValue(&result, &list);
                DestroyScriptValue(&list, SCRIPT_VALUE_LOCAL);
            } else if (desc->type & ARG_WORD) {
                getter(source, &wordResult);
                SetScriptValueInt(&result, wordResult);
            } else if (desc->type & ARG_OBJECT) {
                getter(source, &pointerResult);
                SetScriptValuePointerB(&result, (void*)pointerResult);
            }
            break;
        }
    }
    CopyConstructScriptValue(out, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return out;
}

// Converts value as a property of the builder's type and appends it, as a new node, to the list
// (the list getters of ARG_LIST properties call it for each element, through the builder).
s32 AppendPropertyToScriptList(ScriptListBuilder* self, void* value)
{
    PropertyDescriptor desc;
    ScriptValue converted;
    FillMemory(&desc, 0, sizeof(PropertyDescriptor));
    desc.flags = PROP_GET_FIELD;
    desc.type = self->type;
    desc.getter = 0;
    ScriptValueNode* node = NewScriptValueNode();
    // retail schedules this call as one whose result is unused, as a call of a function giving
    // nothing back
    ((void (*)(ScriptValue*, void*, PropertyDescriptor*))ReadPropertyValue)(&converted, value, &desc);
    AssignScriptValue(node, &converted);
    DestroyScriptValue(&converted, SCRIPT_VALUE_LOCAL);
    if (self->head != 0) {
        self->tail->next = node;
    } else {
        self->head = node;
    }
    self->tail = node;
    return 1;
}

// Whether the value at val, read as the filter's property type (float, bool, int-like, word or
// object pointer), equals any element of the script list in the filter; no list, or a type that
// cannot be compared (vectors, matrices and the like), gives 0.
s32 ScriptListContainsValue(ScriptValueFilter* filter, void* val)
{
    ScriptValue probe;
    ScriptValueNode* node;
    InitScriptValue(&probe);
    node = filter->list;
    if (node) {
        // The value as a script value of the filter's type; the payload types cannot be compared
        switch (filter->type) {
        case ARG_FLOAT:
            SetScriptValueFloat(&probe, *(f32*)val);
            break;
        case ARG_BOOL:
            SetScriptValueBool(&probe, *(s32*)val);
            break;
        case ARG_VECTOR_A: case ARG_MATRIX: case ARG_VECTOR_B: case ARG_PAIR: case ARG_TRIPLE: case ARG_NONE:
            break;
        CASE_INT_ARG_KINDS:
            SetScriptValueInt(&probe, *(s32*)val);
            break;
        default:
            if (filter->type & ARG_WORD) {
                SetScriptValueInt(&probe, *(s32*)val);
            } else if (filter->type & ARG_OBJECT) {
                SetScriptValuePointerB(&probe, *(void**)val);
            }
            break;
        }
        // Look for it in the list
        while (node) {
            if (AreScriptValuesEqual(node, &probe)) {
                DestroyScriptValue(&probe, SCRIPT_VALUE_LOCAL);
                return 1;
            }
            node = node->next;
        }
    }
    DestroyScriptValue(&probe, SCRIPT_VALUE_LOCAL);
    return 0;
}

// Stores count script values into the memory at the pointers dsts, each by its kind from kinds
// (ScriptArgKind): an int or a float is converted from the other number type if need be, a
// matrix, vector, pair or triple is copied from its payload, and bool, word and object kinds store
// the value's word. Gives back SCRIPT_TAG_NOTHING. The script functions (StoreScriptArgumentsVa)
// and WritePropertyValue's field stores use it.
ScriptValue* StoreScriptArguments(ScriptValue* out, s32 count, ScriptValue* args, const u32* kinds, void** dsts)
{
    ScriptValue arg;
    ScriptValue converted;
    ScriptValue intValue;
    ScriptValue floatValue;
    s32 i;
    InitScriptValue(&arg);
    for (i = 0; i < count; i++) {
        AssignScriptValue(&arg, args + i);
        u32 kind = kinds[i];
        void* dst = dsts[i];
        switch (kind) {
        // The integer types, converted unless the value is already an integer
        CASE_INT_ARG_KINDS:
        case ARG_PROPERTY_ID:
            if (arg.tag == SCRIPT_TAG_INT) {
                *(s32*)dst = arg.i;
                break;
            }
            InitScriptValue(&converted);
            ConvertScriptValueToInt(&intValue, &arg);
            AssignScriptValue(&converted, &intValue);
            DestroyScriptValue(&intValue, SCRIPT_VALUE_LOCAL);
            *(s32*)dst = converted.i;
            DestroyScriptValue(&converted, SCRIPT_VALUE_LOCAL);
            break;
        // A float, converted unless the value is already one
        case ARG_FLOAT:
            if (arg.tag == SCRIPT_TAG_FLOAT) {
                *(f32*)dst = arg.f;
            } else {
                InitScriptValue(&converted);
                ConvertScriptValueToFloat(&floatValue, &arg);
                AssignScriptValue(&converted, &floatValue);
                DestroyScriptValue(&floatValue, SCRIPT_VALUE_LOCAL);
                *(f32*)dst = converted.f;
                DestroyScriptValue(&converted, SCRIPT_VALUE_LOCAL);
            }
            break;
        // The payload types copy their payload
        case ARG_MATRIX:
            *(Mat3*)dst = *(Mat3*)arg.p;
            break;
        case ARG_VECTOR_A:
        case ARG_VECTOR_B:
            *(Quad16*)dst = *(Quad16*)arg.p;
            break;
        case ARG_PAIR:
            *(ScriptPair*)dst = *(ScriptPair*)arg.p;
            break;
        case ARG_TRIPLE:
            *(ScriptTriple*)dst = *(ScriptTriple*)arg.p;
            break;
        // Words and object pointers store the value's word, as bool does (tested one after the
        // other: one combined test is 3 instructions shorter than retail)
        default:
            if (kind & ARG_WORD) {
                *(s32*)dst = arg.i;
            } else if (kind & ARG_OBJECT) {
                *(s32*)dst = arg.i;
            }
            break;
        case ARG_BOOL:
            *(s32*)dst = arg.i;
            break;
        case ARG_NONE:
            break;
        }
    }
    SetScriptValueTag(&arg, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(out, &arg);
    DestroyScriptValue(&arg, SCRIPT_VALUE_LOCAL);
    return out;
}

// Builds a script value holding a list from count values: each value is converted as a property of
// the type given in kinds[i] and appended. An empty list becomes SCRIPT_TAG_EMPTY_LIST.
ScriptValue* BuildScriptListFromPairs(ScriptValue* self, s32 count, s32* kinds, sptr* vals)
{
    ScriptValue result;
    ScriptListBuilder list;
    InitScriptValue(&result);
    list.head = 0;
    list.tail = 0;
    for (s32 i = 0; i < count; i++) {
        list.type = kinds[i];
        AppendPropertyToScriptList(&list, (void*)vals[i]);
    }
    if (list.head) {
        SetScriptValueChain(&result, list.head);
    } else {
        SetScriptValueTag(&result, SCRIPT_TAG_EMPTY_LIST);
    }
    CopyConstructScriptValue(self, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return self;
}

// Writes a script value into an object's property by the descriptor (UpdateObjectProperty): stored
// directly into the field at an offset (PROP_SET_FIELD, through StoreScriptArguments) or passed to
// the setter method or function, converted to the property's type (ints and floats are converted
// from the other number type; the other types pass the value's payload). Gives back
// SCRIPT_TAG_NOTHING.
ScriptValue* WritePropertyValue(ScriptValue* out, void* base, PropertyDescriptor* desc, ScriptValue* val)
{
    ScriptValue result;
    ScriptValue converted;
    ScriptValue intValue;
    ScriptValue floatValue;
    void* dst[1];
    PropertySetter setter;
    void* target;
    InitScriptValue(&result);
    result.tag = SCRIPT_TAG_NOTHING;
    // Store into the field at an offset, in the object or in the object the target function gives
    if (desc->flags & PROP_SET_FIELD) {
        if (desc->flags & PROP_IN_TARGET) {
            dst[0] = (char*)desc->target(base, PROPERTY_TARGET_WRITE) + desc->putter;
        } else {
            dst[0] = (char*)base + desc->putter;
        }
        // the descriptor's first word is its type, the one kind StoreScriptArguments needs
        StoreScriptArguments(&converted, 1, val, (const u32*)desc, dst);
        AssignScriptValue(&result, &converted);
        DestroyScriptValue(&converted, SCRIPT_VALUE_LOCAL);
    } else {
        // Otherwise call the setter, a function (PROP_SET_FUNCTION) or a method slot of the
        // object, with the value converted to the property's type
        target = (desc->flags & PROP_IN_TARGET) ? desc->target(base, PROPERTY_TARGET_WRITE) : base;
        setter = (desc->flags & PROP_SET_FUNCTION) ? (PropertySetter)desc->putter
                                                   : *(PropertySetter*)(*(char**)base + desc->putter);
        switch (desc->type) {
        CASE_INT_ARG_KINDS: {
            s32 intArg;
            if (val->tag == SCRIPT_TAG_INT) {
                intArg = val->i;
            } else {
                InitScriptValue(&converted);
                ConvertScriptValueToInt(&intValue, val);
                AssignScriptValue(&converted, &intValue);
                DestroyScriptValue(&intValue, SCRIPT_VALUE_LOCAL);
                intArg = converted.i;
                DestroyScriptValue(&converted, SCRIPT_VALUE_LOCAL);
            }
            setter(target, intArg);
            break;
        }
        case ARG_FLOAT: {
            f32 floatArg;
            if (val->tag == SCRIPT_TAG_FLOAT) {
                floatArg = val->f;
            } else {
                InitScriptValue(&converted);
                ConvertScriptValueToFloat(&floatValue, val);
                AssignScriptValue(&converted, &floatValue);
                DestroyScriptValue(&floatValue, SCRIPT_VALUE_LOCAL);
                floatArg = converted.f;
                DestroyScriptValue(&converted, SCRIPT_VALUE_LOCAL);
            }
            ((void (*)(void*, f32))setter)(target, floatArg);
            break;
        }
        case ARG_BOOL:
            setter(target, val->i);
            break;
        // The payload types pass their payload (one call per case: merged into one case, the
        // registers of the setter and the target swap)
        case ARG_VECTOR_A:
            ((PropertyPayloadSetter)setter)(target, val->p);
            break;
        case ARG_MATRIX:
            ((PropertyPayloadSetter)setter)(target, val->p);
            break;
        case ARG_VECTOR_B:
            ((PropertyPayloadSetter)setter)(target, val->p);
            break;
        case ARG_PAIR:
            ((PropertyPayloadSetter)setter)(target, val->p);
            break;
        case ARG_TRIPLE:
            ((PropertyPayloadSetter)setter)(target, val->p);
            break;
        case ARG_NONE:
            break;
        default:
            if (desc->type & ARG_WORD) {
                setter(target, val->i);
            } else if (desc->type & ARG_OBJECT) {
                ((PropertyPayloadSetter)setter)(target, val->p);
            }
            break;
        }
    }
    CopyConstructScriptValue(out, &result);
    DestroyScriptValue(&result, SCRIPT_VALUE_LOCAL);
    return out;
}

// Reads property id of the object into self: the descriptor's value for registry ids, and for the
// extra ids the object's keyed list.
ScriptValue* GetObjectProperty(ScriptValue* self, BaseObject* object, s32 id)
{
    if (id < PROPERTY_EXTRA_ID_FIRST) {
        PropertyDescriptor* desc = FindPropertyDescriptor(object, id);
        ReadPropertyValue(self, object, desc);
    } else {
        ScriptValue value;
        InitScriptValue(&value);
        FindKeyedValue((KeyedScriptValueList*)object->keyedList, id, &value);
        CopyConstructScriptValue(self, &value);
        DestroyScriptValue(&value, SCRIPT_VALUE_LOCAL);
    }
    return self;
}

// Writes property key of the object: through its descriptor for registry ids, else into the
// object's keyed list.
ScriptValue* UpdateObjectProperty(ScriptValue* self, BaseObject* object, s32 key, ScriptValue* value)
{
    if (key < PROPERTY_EXTRA_ID_FIRST) {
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
    if (FindKeyedValue((KeyedScriptValueList*)object->keyedList, key, 0)) {
        // the list is read again after the lookup, as retail does
        UpdateKeyedValue(self, (KeyedScriptValueList*)object->keyedList, key, value);
    } else {
        AddKeyedValue(self, (KeyedScriptValueList*)object->keyedList, key, value);
    }
    return self;
}

// Collects count variadic arguments (8 bytes each) from the register-saved list and stores them as
// script arguments by kind: the script functions (object_host_functions.cpp) call it with the
// addresses of their locals.
ScriptValue* StoreScriptArgumentsVa(ScriptValue* ret, s32 count, ScriptValue* args, const void* kinds, ...)
{
    void* values[32];
    // the variadic slots start 32 bytes (four 8-byte register slots) before the one after kinds
    char* ap = (char*)__builtin_next_arg(kinds) - 32;
    if (count > 0) {
        void** dst = values;
        s32 left = count;
        do {
            *dst = VA_ARG_WORD(ap, void*);
            dst++;
            left--;
        } while (left != 0);
    }
    StoreScriptArguments(ret, count, args, (const u32*)kinds, values);
    return ret;
}

// Starts a DMA chain from main memory into the scratchpad for the (size, address) pairs given as
// arguments (a zero size ends them): lays the blocks out one after another from the transfer's
// base, 16-byte aligned, each after a quadword for its tag, waits for an earlier copy out of the
// scratchpad to finish and starts the channel. The other buffer than the current one is filled.
void StartToSprChain(s32 size, ...)
{
    char* ap;
    SprTransfer* transfer = &g_sprTransfers[1 - g_sprTransferIndex];
    s32 block = 0;
    ap = (char*)__builtin_next_arg(size) - (8 - __builtin_args_info(0)) * 8;
    u32 sprAddress = transfer->base;
    // Wait until this buffer's last copy out of the scratchpad is done
    if (transfer->state == SPR_TRANSFER_SENDING_BACK) {
        WaitDmaChannel(g_fromSprChannel, 0, 0);
    }
    transfer->state = SPR_TRANSFER_SENT_IN;
    s32 source = VA_ARG_WORD(ap, s32);
    // Each block, 16-byte aligned after a quadword for its tag: a REF tag to its source, REFE
    // for the last
    if (size != 0) {
        do {
            s32 nextSize = VA_ARG_WORD(ap, s32);
            size = (size + 15) & ~15;
            sprAddress += sizeof(DmaTag);
            transfer->sizes[block] = size;
            transfer->addrs[block] = sprAddress;
            sprAddress += size;
            s32 nextSource = VA_ARG_WORD(ap, s32);
            if (source != 0) {
                transfer->tags[block].lo = (u64)(size >> 4) | ((u64)(nextSource != 0 ? DMA_TAG_REF : DMA_TAG_REFE) << DMA_TAG_ID_SHIFT) | ((u64)source << 32);
            }
            source = nextSource;
            size = nextSize;
            block++;
        } while (size != 0);
    }
    transfer->count = block;
    // Send the chain, tags included, into the scratchpad at the buffer's base
    DmaChannel* channel = g_toSprChannel;
    channel->chcr |= DMA_CHCR_TTE;
    channel->sadr = (transfer->base & EE_PHYSICAL_MASK) | DMA_MADR_SPR;
    StartDmaChain(channel, (void*)((u32)transfer->tags & EE_PHYSICAL_MASK));
}

// Starts a DMA chain from the scratchpad back to main memory for the buffers given as the arguments
// (zero ends them): writes a tag with each destination address before each of the last blocks of
// the current transfer (StartToSprChain laid them out), the last one ending the chain, and starts
// the channel; the other transfer buffer is then marked free if it was being copied.
void StartFromSprChain(void* first, ...)
{
    s32 dsts[SPR_TRANSFER_MAX_BLOCKS];
    SprTransfer* transfer = &g_sprTransfers[g_sprTransferIndex];
    s32 block = 0;
    s32 dst = (s32)first;
    transfer->state = SPR_TRANSFER_SENDING_BACK;
    WaitDmaChannel(g_fromSprChannel, 0, 0);
    // The destination addresses, up to the 0 that ends them (the variadic slots start 56 bytes,
    // seven 8-byte register slots, before the one after first)
    char* ap = (char*)__builtin_next_arg(first) - 56;
    while (dst) {
        dsts[block] = dst;
        dst = VA_ARG_WORD(ap, s32);
        block++;
    }
    // The last blocks laid out go back to them: a CNT tag before each in the scratchpad, END
    // for the last
    s32 i = 0;
    block = transfer->count - block;
    while (block < transfer->count - 1) {
        *(u64*)(transfer->addrs[block] - sizeof(DmaTag)) = ((transfer->sizes[block] >> 4) | DMA_TAG_CNT) | ((u64)dsts[i] << 32);
        block++;
        i++;
    }
    DmaChannel* channel = g_fromSprChannel;
    *(u64*)(transfer->addrs[block] - sizeof(DmaTag)) = ((transfer->sizes[block] >> 4) | DMA_TAG_END) | ((u64)dsts[i] << 32);
    // Start the copy out of the scratchpad (the tags stay behind); the other buffer, if it was
    // being copied out, is free
    channel->chcr &= ~DMA_CHCR_TTE;
    channel->sadr = (transfer->base & EE_PHYSICAL_MASK) + DMA_MADR_SPR;
    StartDmaChainToMemory(channel);
    transfer = &g_sprTransfers[1 - g_sprTransferIndex];
    if (transfer->state == SPR_TRANSFER_SENDING_BACK) transfer->state = SPR_TRANSFER_DONE;
}

LINKER_REMNANT(func_001C27A8);
