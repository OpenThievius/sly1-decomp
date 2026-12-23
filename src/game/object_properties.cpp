// SPDX-License-Identifier: CC0-1.0
// The script entries of a level, the reading and writing of object properties, and the transfers of
// data into the scratchpad and back.
#include "common.h"
#include "script_value.h"
#include "script_builtin.h"
#include "placed_object.h"
#include "world.h"
#include "base_object.h"
#include "shapes.h"
#include "property_descriptor.h"
#include "spr_transfer.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/script_memory.h"
#include "functions/buffered_stream.h"
#include "dma_channel.h"
#include "script_list.h"
#include "ee_registers.h"
#include "script_collector.h"
#include "varargs.h"
#include "functions/script_machine.h"
#include "functions/dma.h"
#include "functions/memory_set.h"
#include "functions/object_properties.h"
#include "functions/packet_writer.h"
#include "functions/property_registry.h"
#include "functions/script_value.h"
#include "functions/world.h"

// Property ids from this one up are not in the registry: they are the custom properties that scripts
// give an object (BaseObject::customProperties).
#define PROPERTY_CUSTOM_ID_FIRST 0x495

// PropertyDescriptor::target's second argument: whether the object is wanted for a read or a write.
#define PROPERTY_TARGET_READ 0
#define PROPERTY_TARGET_WRITE 1

// The case labels of the ScriptArgKinds that are read and written as an int; no property has kind 8, 16 or 17.
#define CASE_INT_ARG_KINDS \
    case ARG_INT: case ARG_ID: case ARG_CLASS_KIND: case 8: \
    case ARG_SOUND_ID: case ARG_LEVEL: case 16: case 17

// A property's getter, a function or a method slot: fills `out` with the value of `obj`.
typedef void (*PropertyGetterFn)(void* obj, void* out);
// A property's setter, a function or a method slot: stores `value` into `obj`.
typedef void (*PropertySetterFn)(void* obj, s32 value);
typedef void (*PropertyPayloadSetterFn)(void* obj, void* payload);  // of the kinds with a payload, and of ARG_OBJECT

// Transfer `index`: its tags, read uncached, and its half of the scratchpad.
static inline SprTransfer MakeSprTransfer(s32 index)
{
    SprTransfer transfer;
    FillMemory(&transfer, 0, sizeof(SprTransfer));
    transfer.tags = (DmaTag*)((u32)(index != 0 ? g_sprChainTagsB : g_sprChainTagsA) | EE_UNCACHED);
    transfer.base = EE_SCRATCHPAD + index * SPR_BUFFER_SIZE;
    return transfer;
}

// The two scratchpad transfers: while the current one's blocks are worked on, the other half is loaded.
SprTransfer g_sprTransfers[] = { MakeSprTransfer(0), MakeSprTransfer(1) };
s32 g_sprTransferIndex = 0;
// The transfers' chain tags.
DmaTag g_sprChainTagsA[SPR_TRANSFER_BLOCK_CAPACITY] __attribute__((aligned(64)));
DmaTag g_sprChainTagsB[SPR_TRANSFER_BLOCK_CAPACITY] __attribute__((aligned(64)));

// Reads the script entries of a level that is loading, makes the world's script scope with an empty
// list of scheduled calls, and evaluates each entry once in a scope of its own. The objects created with
// an entry's index share its scope as their scriptScope (CreateObject), so what the entry defines
// under a script event's number is their handler of that event.
void LoadScriptEntryTable(World* self, BufferedStream* stream)
{
    ScriptValue emptyList;
    s32 i;
    self->scriptEntryCount = ReadStreamU32(stream);
    self->scriptEntries = (WorldScriptEntry*)AllocateFrontMemory(self->scriptEntryCount * sizeof(WorldScriptEntry));
    s32 nameCount = ReadStreamU32(stream);
    s32 debugBlockCount = ReadStreamU32(stream);
    for (i = 0; i < self->scriptEntryCount; i++) {
        WorldScriptEntry* entry = self->scriptEntries + i;
        entry->expr = ReadScriptList(stream);
        entry->scope = NULL;
        if (g_scriptStreamHasDebugInfo) {
            SkipStreamString(stream);
            SkipStreamString(stream);
            SkipStreamString(stream);
        }
    }
    if (g_scriptStreamHasDebugInfo) {
        for (s32 name = 0; name < nameCount; name++) {
            SkipStreamString(stream);
        }
        for (s32 block = 0; block < debugBlockCount; block++) {
            SkipStreamString(stream);
        }
    }
    self->scriptScope = NewScriptScope();
    AddScriptRootScope(&g_scriptCollector, self->scriptScope);
    // The names' keys count from 0, so this one is free
    self->scheduledCallsKey = nameCount;
    SetScriptValueTag(&emptyList, SCRIPT_TAG_EMPTY_LIST);
    DefineScriptVariable(self->scriptScope, self->scheduledCallsKey, &emptyList);
    for (i = 0; i < self->scriptEntryCount; i++) {
        ScriptValue result;
        result = EvalScriptEntry(i, self);
    }
}

// Returns the scope of the world's script entry `index` (none for -1) and keeps it from collection.
ScriptScope* GetScriptEntryScope(s32 index, World* self)
{
    if (index == -1) {
        return NULL;
    }
    ScriptScope* scope = self->scriptEntries[index].scope;
    if (scope) {
        AddScriptRootScope(&g_scriptCollector, scope);
    }
    return scope;
}

// Evaluates the world's script entry `index` in a new scope, unless it already has one.
ScriptValue EvalScriptEntry(s32 index, World* world)
{
    ScriptValue result;
    if (world->scriptEntries[index].expr && !world->scriptEntries[index].scope) {
        world->scriptEntries[index].scope = NewScriptScope();
        result = EvalScriptExpression(world->scriptEntries[index].expr, world->scriptEntries[index].scope);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Returns the descriptor of the property of this id in the object's class, or null.
PropertyDescriptor* FindPropertyDescriptor(BaseObject* self, s32 id)
{
    const PropertyList* list = &g_propertyRegistry.lists[self->desc->head.id];
    s32 lo = 0;
    s32 hi = list->count - 1;
    const PropertyEntry* entries = list->entries;

    while (lo <= hi) {
        s32 mid = (lo + hi) >> 1;
        s32 midId = entries[mid].id;
        if (midId == id) {
            return entries[mid].prop;
        }
        if (id < midId) {
            hi = mid - 1;
        } else {
            lo = mid + 1;
        }
    }
    return NULL;
}

// Returns the script list that `fill` builds from the object: values of the given type.
ScriptValue BuildScriptListFromCallback(void* obj, s32 type, PropertyGetterFn fill)
{
    ScriptValue result;
    ScriptListBuilder builder;
    builder.type = type;
    builder.head = NULL;
    builder.tail = NULL;
    fill(obj, &builder);
    if (builder.head) {
        SetScriptValueList(&result, builder.head);
    } else {
        SetScriptValueTag(&result, SCRIPT_TAG_EMPTY_LIST);
    }
    return result;
}

// Returns the value of an object's property: a reference to its method that the script can call
// (PROP_CALLABLE), the field at an offset (PROP_GET_FIELD), or what its getter stores.
ScriptValue ReadPropertyValue(void* base, PropertyDescriptor* desc)
{
    ScriptValue result;
    s32 intResult, boolResult, wordResult, pointerResult;
    f32 floatResult;
    char* source;           // the field's address, or the object the getter is called on
    PropertyGetterFn getter;
    if (desc->flags & PROP_CALLABLE) {
        ScriptBoundMethod* method = NewScriptBoundMethod();
        method->self = base;
        method->fn = (ScriptMethodFn)desc->method;
        method->argCount = desc->argCount;
        SetScriptValueMethod(&result, method);
    } else if (desc->flags & PROP_GET_FIELD) {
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
        case ARG_VECTOR: {
            Vec4* payload = AcquireVectorPayload();
            *payload = *(Vec4*)source;
            SetScriptValueVector(&result, payload);
            break;
        }
        case ARG_MATRIX: {
            Mat4A* payload = AcquireMatrixPayload();
            CopyRotationMatrix(payload, (const Mat4A*)source);
            SetScriptValueMatrix(&result, payload);
            break;
        }
        case ARG_QUADRATIC: {
            PaddedQuadratic* payload = AcquireQuadraticPayload();
            *payload = *(PaddedQuadratic*)source;
            SetScriptValueQuadratic(&result, payload);
            break;
        }
        case ARG_PAIR: {
            ScriptFloatPair* payload = AcquirePairPayload();
            *payload = *(ScriptFloatPair*)source;
            SetScriptValuePair(&result, payload);
            break;
        }
        case ARG_TRIPLE: {
            ScriptFloatTriple* payload = AcquireTriplePayload();
            *payload = *(ScriptFloatTriple*)source;
            SetScriptValueTriple(&result, payload);
            break;
        }
        case ARG_COLOR:
            break;
        default:
            if (desc->type & ARG_ENUM) {
                SetScriptValueInt(&result, *(s32*)source);
            } else if (desc->type & ARG_OBJECT) {
                SetScriptValueObject(&result, (void*)*(s32*)source);
            }
            break;
        }
    } else {
        // The getter is a function or a method slot of the object
        if (desc->flags & PROP_IN_TARGET) {
            source = (char*)desc->target(base, PROPERTY_TARGET_READ);
        } else {
            source = (char*)base;
        }
        if (desc->flags & PROP_GET_FUNCTION) {
            getter = (PropertyGetterFn)desc->getter;
        } else {
            getter = *(PropertyGetterFn*)(*(char**)base + desc->getter);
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
        case ARG_VECTOR: {
            Vec4* payload = AcquireVectorPayload();
            getter(source, payload);
            SetScriptValueVector(&result, payload);
            break;
        }
        case ARG_MATRIX: {
            Mat4A* payload = AcquireMatrixPayload();
            getter(source, payload);
            ClearMatrixTranslation(payload);
            SetScriptValueMatrix(&result, payload);
            break;
        }
        case ARG_QUADRATIC: {
            PaddedQuadratic* payload = AcquireQuadraticPayload();
            getter(source, payload);
            SetScriptValueQuadratic(&result, payload);
            break;
        }
        case ARG_PAIR: {
            ScriptFloatPair* payload = AcquirePairPayload();
            getter(source, payload);
            SetScriptValuePair(&result, payload);
            break;
        }
        case ARG_TRIPLE: {
            ScriptFloatTriple* payload = AcquireTriplePayload();
            getter(source, payload);
            SetScriptValueTriple(&result, payload);
            break;
        }
        case ARG_COLOR:
            break;
        default:
            // ARG_LIST is the sign bit: the getter fills a list, always from the object itself
            if (desc->type < 0) {
                result = BuildScriptListFromCallback(base, desc->type & ~ARG_LIST, getter);
            } else if (desc->type & ARG_ENUM) {
                getter(source, &wordResult);
                SetScriptValueInt(&result, wordResult);
            } else if (desc->type & ARG_OBJECT) {
                getter(source, &pointerResult);
                SetScriptValueObject(&result, (void*)pointerResult);
            }
            break;
        }
    }
    return result;
}

// Appends the value at `value`, of the builder's type, to the list; the getters of ARG_LIST
// properties call it for each element.
s32 AppendValueToScriptList(ScriptListBuilder* self, void* value)
{
    PropertyDescriptor desc;
    FillMemory(&desc, 0, sizeof(PropertyDescriptor));
    desc.flags = PROP_GET_FIELD;
    desc.type = self->type;
    desc.getter = 0;    // the value itself is the field
    ScriptCell* cell = NewScriptCell();
    cell->value = ReadPropertyValue(value, &desc);
    if (self->head) {
        self->tail->next = cell;
    } else {
        self->head = cell;
    }
    self->tail = cell;
    return 1;
}

// Whether the value at `value`, of the list's type, is in the script list. Vectors, matrices,
// quadratics, pairs and triples are never found.
s32 IsValueInScriptList(ScriptListBuilder* list, void* value)
{
    ScriptValue probe;
    ScriptCell* cell = list->head;
    if (cell) {
        switch (list->type) {
        case ARG_FLOAT:
            SetScriptValueFloat(&probe, *(f32*)value);
            break;
        case ARG_BOOL:
            SetScriptValueBool(&probe, *(s32*)value);
            break;
        case ARG_VECTOR: case ARG_MATRIX: case ARG_QUADRATIC: case ARG_PAIR: case ARG_TRIPLE: case ARG_COLOR:
            break;
        CASE_INT_ARG_KINDS:
            SetScriptValueInt(&probe, *(s32*)value);
            break;
        default:
            if (list->type & ARG_ENUM) {
                SetScriptValueInt(&probe, *(s32*)value);
            } else if (list->type & ARG_OBJECT) {
                SetScriptValueObject(&probe, *(void**)value);
            }
            break;
        }
        while (cell) {
            if (AreScriptValuesEqual(&cell->value, &probe)) {
                return 1;
            }
            cell = cell->next;
        }
    }
    return 0;
}

// Stores each script value at the pointer of the same index in dsts, as the ScriptArgKind of that index
// says: numbers are converted to the kind's own type, payloads copied, and other values stored as
// their word.
ScriptValue StoreScriptArguments(s32 count, ScriptValue* args, const s32* kinds, void** dsts)
{
    ScriptValue arg;
    for (s32 i = 0; i < count; i++) {
        arg = args[i];
        s32 kind = kinds[i];
        void* dst = dsts[i];
        switch (kind) {
        CASE_INT_ARG_KINDS:
        case ARG_PROPERTY_ID:
            if (arg.tag == SCRIPT_TAG_INT) {
                *(s32*)dst = arg.i;
            } else {
                ScriptValue converted;
                converted = ConvertScriptValueToInt(&arg);
                *(s32*)dst = converted.i;
            }
            break;
        case ARG_FLOAT:
            if (arg.tag == SCRIPT_TAG_FLOAT) {
                *(f32*)dst = arg.f;
            } else {
                ScriptValue converted;
                converted = ConvertScriptValueToFloat(&arg);
                *(f32*)dst = converted.f;
            }
            break;
        case ARG_MATRIX:
            *(Mat3*)dst = *arg.rotation;
            break;
        case ARG_VECTOR:
        case ARG_QUADRATIC:
            *(Vec4*)dst = *arg.vector;
            break;
        case ARG_PAIR:
            *(ScriptFloatPair*)dst = *arg.pair;
            break;
        case ARG_TRIPLE:
            *(ScriptFloatTriple*)dst = *arg.triple;
            break;
        default:
            if (kind & ARG_ENUM) {
                *(s32*)dst = arg.i;
            } else if (kind & ARG_OBJECT) {
                *(s32*)dst = arg.i;
            }
            break;
        case ARG_BOOL:
            *(s32*)dst = arg.i;
            break;
        case ARG_COLOR:
            break;
        }
    }
    SetScriptValueTag(&arg, SCRIPT_TAG_NOTHING);
    return arg;
}

// Returns the script list of the values at the pointers in `values`, each of the kind of the same index.
ScriptValue BuildScriptListFromValues(s32 count, const s32* kinds, void** values)
{
    ScriptValue result;
    ScriptListBuilder list;
    list.head = NULL;
    list.tail = NULL;
    for (s32 i = 0; i < count; i++) {
        list.type = kinds[i];
        AppendValueToScriptList(&list, values[i]);
    }
    if (list.head) {
        SetScriptValueList(&result, list.head);
    } else {
        SetScriptValueTag(&result, SCRIPT_TAG_EMPTY_LIST);
    }
    return result;
}

// Writes a script value to an object's property: stores it in the field at an offset
// (PROP_SET_FIELD) or passes it to the setter, a function or a method slot of the object.
ScriptValue WritePropertyValue(void* base, PropertyDescriptor* desc, ScriptValue* value)
{
    ScriptValue result;
    void* field;
    PropertySetterFn setter;
    void* target;
    result.tag = SCRIPT_TAG_NOTHING;
    if (desc->flags & PROP_SET_FIELD) {
        if (desc->flags & PROP_IN_TARGET) {
            field = (char*)desc->target(base, PROPERTY_TARGET_WRITE) + desc->putter;
        } else {
            field = (char*)base + desc->putter;
        }
        result = StoreScriptArguments(1, value, &desc->type, &field);
    } else {
        target = (desc->flags & PROP_IN_TARGET) ? desc->target(base, PROPERTY_TARGET_WRITE) : base;
        setter = (desc->flags & PROP_SET_FUNCTION) ? (PropertySetterFn)desc->putter
                                                   : *(PropertySetterFn*)(*(char**)base + desc->putter);
        switch (desc->type) {
        CASE_INT_ARG_KINDS: {
            s32 intArg;
            if (value->tag == SCRIPT_TAG_INT) {
                intArg = value->i;
            } else {
                ScriptValue converted;
                converted = ConvertScriptValueToInt(value);
                intArg = converted.i;
            }
            setter(target, intArg);
            break;
        }
        case ARG_FLOAT: {
            f32 floatArg;
            if (value->tag == SCRIPT_TAG_FLOAT) {
                floatArg = value->f;
            } else {
                ScriptValue converted;
                converted = ConvertScriptValueToFloat(value);
                floatArg = converted.f;
            }
            ((void (*)(void*, f32))setter)(target, floatArg);
            break;
        }
        case ARG_BOOL:
            setter(target, value->i);
            break;
        case ARG_VECTOR:
            ((PropertyPayloadSetterFn)setter)(target, value->p);
            break;
        case ARG_MATRIX:
            ((PropertyPayloadSetterFn)setter)(target, value->p);
            break;
        case ARG_QUADRATIC:
            ((PropertyPayloadSetterFn)setter)(target, value->p);
            break;
        case ARG_PAIR:
            ((PropertyPayloadSetterFn)setter)(target, value->p);
            break;
        case ARG_TRIPLE:
            ((PropertyPayloadSetterFn)setter)(target, value->p);
            break;
        case ARG_COLOR:
            break;
        default:
            if (desc->type & ARG_ENUM) {
                setter(target, value->i);
            } else if (desc->type & ARG_OBJECT) {
                ((PropertyPayloadSetterFn)setter)(target, value->p);
            }
            break;
        }
    }
    return result;
}

// Returns the object's property of this id, registered or custom.
// Bug: for a custom property, an object without any has a null list, which is searched all the same.
ScriptValue GetObjectProperty(BaseObject* object, s32 id)
{
    if (id < PROPERTY_CUSTOM_ID_FIRST) {
        PropertyDescriptor* desc = FindPropertyDescriptor(object, id);
        return ReadPropertyValue(object, desc);
    }
    ScriptValue value;
    LookupScriptBinding(object->customProperties, id, &value);
    return value;
}

// Writes the object's property of this id, registered or custom (which must already be there).
// Bug: searches a null list as GetObjectProperty does.
ScriptValue UpdateObjectProperty(BaseObject* object, s32 id, ScriptValue* value)
{
    if (id < PROPERTY_CUSTOM_ID_FIRST) {
        PropertyDescriptor* desc = FindPropertyDescriptor(object, id);
        return WritePropertyValue(object, desc, value);
    }
    return UpdateScriptBinding(object->customProperties, id, value);
}

// Adds a custom property that the object does not have yet.
ScriptValue AddCustomObjectProperty(BaseObject* object, s32 id, ScriptValue* value)
{
    EnsureCustomPropertyList(object);
    return AddScriptBinding(object->customProperties, id, value);
}

// Sets a custom property of the object, adding it when the object does not have it.
ScriptValue SetCustomObjectProperty(BaseObject* object, s32 id, ScriptValue* value)
{
    EnsureCustomPropertyList(object);
    if (LookupScriptBinding(object->customProperties, id, NULL)) {
        return UpdateScriptBinding(object->customProperties, id, value);
    }
    return AddScriptBinding(object->customProperties, id, value);
}

// StoreScriptArguments with the destinations as arguments: the script functions of
// object_host_functions.cpp pass the addresses of their locals.
ScriptValue StoreScriptArgumentsVa(s32 count, ScriptValue* args, const s32* kinds, ...)
{
    void* values[32];
    char* ap = VA_START(kinds);
    for (s32 i = 0; i < count; i++) {
        values[i] = VA_ARG_WORD(ap, void*);
    }
    return StoreScriptArguments(count, args, kinds, values);
}

// Sends the blocks given as (size, address) pairs, ended by a zero size, from main memory into the
// scratchpad half that is not current, one after another, each 16-byte aligned after a quadword for
// its tag. A zero address keeps the block's place and sends nothing.
void StartToSprChain(s32 size, ...)
{
    SprTransfer* transfer = &g_sprTransfers[1 - g_sprTransferIndex];
    s32 block = 0;
    char* ap = VA_START(size);
    u32 sprAddress = transfer->base;
    // Its last copy out of the scratchpad must be done
    if (transfer->state == SPR_TRANSFER_SENDING_BACK) {
        WaitDmaChannel(g_fromSprChannel, DMA_WAIT_BLOCK, 0);
    }
    transfer->state = SPR_TRANSFER_SENT_IN;
    s32 source = VA_ARG_WORD(ap, s32);
    while (size != 0) {
        s32 nextSize = VA_ARG_WORD(ap, s32);
        size = (size + 15) & ~15;
        sprAddress += sizeof(DmaTag);
        transfer->sizes[block] = size;
        transfer->addrs[block] = sprAddress;
        sprAddress += size;
        s32 nextSource = VA_ARG_WORD(ap, s32);
        if (source != 0) {
            transfer->tags[block].lo = (u64)(size >> 4)
                | (u64)(nextSource != 0 ? DMA_TAG_REF : DMA_TAG_REFE) | ((u64)source << 32);
        }
        source = nextSource;
        size = nextSize;
        block++;
    }
    transfer->count = block;
    // The tags are sent too
    DmaChannel* channel = g_toSprChannel;
    channel->chcr.control.transferTags = 1;
    channel->sadr = (transfer->base & EE_PHYSICAL_MASK) | DMA_MADR_SPR;
    StartDmaChain(channel, (void*)((u32)transfer->tags & EE_PHYSICAL_MASK));
}

// Sends the last blocks of the current transfer, as StartToSprChain laid them out, from the scratchpad
// back to the main memory addresses given, one per block and ended by null. A block's tag goes in the
// quadword before it. The other transfer is free from here on.
void StartFromSprChain(void* firstDst, ...)
{
    void* dsts[SPR_TRANSFER_BLOCK_CAPACITY];
    SprTransfer* transfer = &g_sprTransfers[g_sprTransferIndex];
    s32 block = 0;
    void* dst = firstDst;
    transfer->state = SPR_TRANSFER_SENDING_BACK;
    WaitDmaChannel(g_fromSprChannel, DMA_WAIT_BLOCK, 0);
    char* ap = VA_START(firstDst);
    while (dst) {
        dsts[block] = dst;
        dst = VA_ARG_WORD(ap, void*);
        block++;
    }
    s32 i = 0;
    block = transfer->count - block;
    while (block < transfer->count - 1) {
        *(u64*)(transfer->addrs[block] - sizeof(DmaTag)) =
            ((transfer->sizes[block] >> 4) | DMA_TAG_CNT) | ((u64)(sptr)dsts[i] << 32);
        block++;
        i++;
    }
    DmaChannel* channel = g_fromSprChannel;
    *(u64*)(transfer->addrs[block] - sizeof(DmaTag)) =
        ((transfer->sizes[block] >> 4) | DMA_TAG_END) | ((u64)(sptr)dsts[i] << 32);
    // The tags stay in the scratchpad
    channel->chcr.control.transferTags = 0;
    channel->sadr = (transfer->base & EE_PHYSICAL_MASK) + DMA_MADR_SPR;
    StartDmaChainToMemory(channel);
    transfer = &g_sprTransfers[1 - g_sprTransferIndex];
    if (transfer->state == SPR_TRANSFER_SENDING_BACK) {
        transfer->state = SPR_TRANSFER_DONE;
    }
}
