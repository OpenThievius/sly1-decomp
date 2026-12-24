// SPDX-License-Identifier: CC0-1.0
// The reading and writing of object properties: the fields, getters and setters the scripts reach by a
// property's id, and the custom properties scripts give an object.
#include "common.h"
#include "script_value.h"
#include "script_builtin.h"
#include "placed_object.h"
#include "base_object.h"
#include "shapes.h"
#include "property_descriptor.h"
#include "functions/matrix.h"
#include "functions/object_class.h"
#include "functions/script_memory.h"
#include "script_list.h"
#include "script_collector.h"
#include "varargs.h"
#include "functions/memory_set.h"
#include "functions/object_properties.h"
#include "functions/property_registry.h"
#include "functions/script_value.h"

// The case labels of the ScriptArgKinds that are read and written as an int.
#define CASE_INT_ARG_KINDS \
    case ARG_INT: case ARG_ID: case ARG_CLASS_KIND: case ARG_RESERVED_8: \
    case ARG_SOUND_ID: case ARG_LEVEL: case ARG_RESERVED_16: case ARG_RESERVED_17

// A property's getter, a function or a method slot: fills `out` with the value of `obj`.
typedef void (*PropertyGetterFn)(void* obj, void* out);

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

// Stores the list that a builder has gathered as a script value.
static inline void FinishScriptList(const ScriptListBuilder* list, ScriptValue* result)
{
    if (list->head) {
        SetScriptValueList(result, list->head);
    } else {
        SetScriptValueTag(result, SCRIPT_TAG_EMPTY_LIST);
    }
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
    FinishScriptList(&builder, &result);
    return result;
}

// Returns the value of an object's property: a reference to its method that the script can call
// (PROP_CALLABLE), the field at an offset (PROP_GET_FIELD), or what its getter stores. A color or a ramp
// profile leaves the value unset.
ScriptValue ReadPropertyValue(void* base, PropertyDescriptor* desc)
{
    ScriptValue result;
    if (desc->flags & PROP_CALLABLE) {
        ScriptBoundMethod* method = NewScriptBoundMethod();
        method->self = base;
        method->fn = (ScriptMethodFn)desc->method;
        method->argCount = desc->argCount;
        SetScriptValueMethod(&result, method);
    } else if (desc->flags & PROP_GET_FIELD) {
        char* field;
        if (desc->flags & PROP_IN_TARGET) {
            field = (char*)desc->target(base, PROPERTY_TARGET_READ) + desc->getter;
        } else {
            field = (char*)base + desc->getter;
        }
        switch (desc->type) {
        CASE_INT_ARG_KINDS:
            SetScriptValueInt(&result, *(s32*)field);
            break;
        case ARG_FLOAT:
            SetScriptValueFloat(&result, *(f32*)field);
            break;
        case ARG_BOOL:
            SetScriptValueBool(&result, *(s32*)field);
            break;
        case ARG_VECTOR: {
            Vec4* payload = AcquireVectorPayload();
            *payload = *(Vec4*)field;
            SetScriptValueVector(&result, payload);
            break;
        }
        case ARG_MATRIX: {
            Mat4A* payload = AcquireMatrixPayload();
            CopyRotationMatrix(payload, (const Mat4A*)field);
            SetScriptValueMatrix(&result, payload);
            break;
        }
        case ARG_QUADRATIC: {
            PaddedQuadratic* payload = AcquireQuadraticPayload();
            *payload = *(PaddedQuadratic*)field;
            SetScriptValueQuadratic(&result, payload);
            break;
        }
        case ARG_PAIR: {
            ScriptFloatPair* payload = AcquirePairPayload();
            *payload = *(ScriptFloatPair*)field;
            SetScriptValuePair(&result, payload);
            break;
        }
        case ARG_TRIPLE: {
            ScriptFloatTriple* payload = AcquireTriplePayload();
            *payload = *(ScriptFloatTriple*)field;
            SetScriptValueTriple(&result, payload);
            break;
        }
        case ARG_COLOR:
            break;
        default:
            if (desc->type & ARG_ENUM) {
                SetScriptValueInt(&result, *(s32*)field);
            } else if (desc->type & ARG_OBJECT) {
                SetScriptValueObject(&result, *(void**)field);
            }
            break;
        }
    } else {
        char* target;
        // The getter is a function or a method slot of the object.
        if (desc->flags & PROP_IN_TARGET) {
            target = (char*)desc->target(base, PROPERTY_TARGET_READ);
        } else {
            target = (char*)base;
        }
        PropertyGetterFn getter;
        if (desc->flags & PROP_GET_FUNCTION) {
            getter = (PropertyGetterFn)desc->getter;
        } else {
            getter = (PropertyGetterFn)GetClassMethod(((BaseObject*)base)->desc, desc->getter);
        }
        switch (desc->type) {
        CASE_INT_ARG_KINDS: {
            s32 intResult;
            getter(target, &intResult);
            SetScriptValueInt(&result, intResult);
            break;
        }
        case ARG_FLOAT: {
            f32 floatResult;
            getter(target, &floatResult);
            SetScriptValueFloat(&result, floatResult);
            break;
        }
        case ARG_BOOL: {
            s32 boolResult;
            getter(target, &boolResult);
            SetScriptValueBool(&result, boolResult);
            break;
        }
        case ARG_VECTOR: {
            Vec4* payload = AcquireVectorPayload();
            getter(target, payload);
            SetScriptValueVector(&result, payload);
            break;
        }
        case ARG_MATRIX: {
            Mat4A* payload = AcquireMatrixPayload();
            getter(target, payload);
            ClearMatrixTranslation(payload);
            SetScriptValueMatrix(&result, payload);
            break;
        }
        case ARG_QUADRATIC: {
            PaddedQuadratic* payload = AcquireQuadraticPayload();
            getter(target, payload);
            SetScriptValueQuadratic(&result, payload);
            break;
        }
        case ARG_PAIR: {
            ScriptFloatPair* payload = AcquirePairPayload();
            getter(target, payload);
            SetScriptValuePair(&result, payload);
            break;
        }
        case ARG_TRIPLE: {
            ScriptFloatTriple* payload = AcquireTriplePayload();
            getter(target, payload);
            SetScriptValueTriple(&result, payload);
            break;
        }
        case ARG_COLOR:
            break;
        default:
            // The getter of a list is always given the object itself.
            if (desc->type & ARG_LIST) {
                result = BuildScriptListFromCallback(base, desc->type & ~ARG_LIST, getter);
            } else if (desc->type & ARG_ENUM) {
                s32 wordResult;
                getter(target, &wordResult);
                SetScriptValueInt(&result, wordResult);
            } else if (desc->type & ARG_OBJECT) {
                void* pointerResult;
                getter(target, &pointerResult);
                SetScriptValueObject(&result, pointerResult);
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
    if (!cell) {
        return 0;
    }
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
    for (; cell; cell = cell->next) {
        if (AreScriptValuesEqual(&cell->value, &probe)) {
            return 1;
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
            *(Vec4*)dst = *arg.vector;
            break;
        case ARG_QUADRATIC:
            *(PaddedQuadratic*)dst = *arg.quadratic;
            break;
        case ARG_PAIR:
            *(ScriptFloatPair*)dst = *arg.pair;
            break;
        case ARG_TRIPLE:
            *(ScriptFloatTriple*)dst = *arg.triple;
            break;
        case ARG_BOOL:
            *(s32*)dst = arg.i;
            break;
        case ARG_COLOR:
            break;
        default:
            if (kind & ARG_ENUM) {
                *(s32*)dst = arg.i;
            } else if (kind & ARG_OBJECT) {
                *(void**)dst = arg.p;
            }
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
    FinishScriptList(&list, &result);
    return result;
}

// Writes a script value to an object's property: stores it in the field at an offset
// (PROP_SET_FIELD) or passes it to the setter, a function or a method slot of the object. A color or a ramp
// profile is not written.
ScriptValue WritePropertyValue(void* base, PropertyDescriptor* desc, ScriptValue* value)
{
    ScriptValue result;
    result.tag = SCRIPT_TAG_NOTHING;
    if (desc->flags & PROP_SET_FIELD) {
        void* field;
        if (desc->flags & PROP_IN_TARGET) {
            field = (char*)desc->target(base, PROPERTY_TARGET_WRITE) + desc->putter;
        } else {
            field = (char*)base + desc->putter;
        }
        result = StoreScriptArguments(1, value, &desc->type, &field);
    } else {
        void* target = (desc->flags & PROP_IN_TARGET) ? desc->target(base, PROPERTY_TARGET_WRITE) : base;
        PropertySetterFn setter = (desc->flags & PROP_SET_FUNCTION)
            ? (PropertySetterFn)desc->putter
            : (PropertySetterFn)GetClassMethod(((BaseObject*)base)->desc, desc->putter);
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
            ((PropertyFloatSetterFn)setter)(target, floatArg);
            break;
        }
        case ARG_BOOL:
            setter(target, value->i);
            break;
        case ARG_VECTOR:
            ((PropertyPayloadSetterFn)setter)(target, value->vector);
            break;
        case ARG_MATRIX:
            ((PropertyPayloadSetterFn)setter)(target, value->matrix);
            break;
        case ARG_QUADRATIC:
            ((PropertyPayloadSetterFn)setter)(target, value->quadratic);
            break;
        case ARG_PAIR:
            ((PropertyPayloadSetterFn)setter)(target, value->pair);
            break;
        case ARG_TRIPLE:
            ((PropertyPayloadSetterFn)setter)(target, value->triple);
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
// Bug: for a custom property, an object without any has a null list, which is searched all the same, and a
// registered property that the object's class lacks is read through a null descriptor.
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
// Bug: searches a null list and uses a null descriptor as GetObjectProperty does.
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
    void* values[SCRIPT_CALL_MAX_ARGS];
    char* ap = VA_START(kinds);
    for (s32 i = 0; i < count; i++) {
        values[i] = VA_ARG_WORD(ap, void*);
    }
    return StoreScriptArguments(count, args, kinds, values);
}
