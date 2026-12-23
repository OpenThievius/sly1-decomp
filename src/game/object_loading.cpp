// SPDX-License-Identifier: CC0-1.0
// The objects of a level as they are created and read: the table of object properties, an object of a class with its
// class's defaults, the property records of its data, and the objects under a parent.
#include "common.h"
#include "class_id.h"
#include "property_descriptor.h"
#include "script_builtin.h"
#include "script_value.h"
#include "buffered_stream.h"
#include "placed_object.h"
#include "world.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/object_finder.h"
#include "functions/global_tables.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/object_host_functions.h"
#include "functions/object_list.h"
#include "functions/script_entries.h"
#include "functions/object_loading.h"
#include "functions/property_registry.h"
#include "functions/script_value.h"
#include "functions/script_memory.h"
#include "functions/world.h"

// The id of the first of the world's keyed objects.
#define FIRST_KEYED_OBJECT_ID 12

// Sets up the table of object properties when the game starts.
void InitObjectProperties(void)
{
    RegisterObjectProperties();
}

// Creates an object of a class: a zeroed record of the class's size, put in the world's lists by id and by
// class and then set up by the class's init method. scriptId names its script scope. A world is made with
// itself as its world.
BaseObject* CreateObject(s32 classIndex, World* world, PlacedObject* parent, s32 id, s32 scriptId)
{
    const BaseObjectDescriptor* classDesc = (const BaseObjectDescriptor*)g_classDescriptorTable[classIndex];
    BaseObject* object = (BaseObject*)AllocateZeroedFrontMemory(classDesc->size);
    object->desc = classDesc;
    object->id = id;
    if (classIndex == CLASS_WORLD) {
        world = (World*)object;
        InitWorldHashLists(world);
    }
    object->parent = parent;
    object->world = world;
    object->scriptScope = GetScriptEntryScope(scriptId, world);
    AppendToList(GetObjectHashList(object->world, object->id), object);
    object->nextOfClass = object->world->objectsByClass[classIndex];
    object->world->objectsByClass[classIndex] = object;
    object->desc->init(object);
    return object;
}

// Reads the value of a property of obj from the level data and sets the property the way its descriptor says:
// as the arguments of a call, in a field, or through a setter.
void ApplyPropertyRecord(void* obj, PropertyDescriptor* desc, BufferedStream* stream)
{
    u32 flags = desc->flags;
    if (flags & PROP_LOAD_CALL) {
        ScriptValue args[SCRIPT_CALL_MAX_ARGS];
        s32 argCount = desc->argCount;
        for (s32 index = 0; index < argCount; index++) {
            // The level data gives each argument's type, the descriptor only their number.
            u32 type = ReadStreamS16(stream);
            switch (type) {
            case ARG_BOOL: {
                s32 value = ReadStreamU8(stream);
                SetScriptValueBool(&args[index], value);
                break;
            }
            case ARG_INT: {
                s32 value = ReadStreamS32(stream);
                SetScriptValueInt(&args[index], value);
                break;
            }
            case ARG_FLOAT: {
                f32 value = ReadStreamFloat(stream);
                SetScriptValueFloat(&args[index], value);
                break;
            }
            case ARG_ID:
            case ARG_CLASS_KIND:
            case ARG_SOUND_ID:
            case ARG_LEVEL:
            case ARG_RESERVED_16:
            case ARG_RESERVED_17:
            case ARG_PROPERTY_ID: {
                s32 value = ReadStreamS16(stream);
                SetScriptValueInt(&args[index], value);
                break;
            }
            case ARG_QUADRATIC: {
                PaddedQuadratic* value = AcquireQuadraticPayload();
                value->c[0] = ReadStreamFloat(stream);
                value->c[1] = ReadStreamFloat(stream);
                value->c[2] = ReadStreamFloat(stream);
                SetScriptValueQuadratic(&args[index], value);
                break;
            }
            case ARG_PAIR: {
                ScriptFloatPair* value = AcquirePairPayload();
                value->v[0] = ReadStreamFloat(stream);
                value->v[1] = ReadStreamFloat(stream);
                SetScriptValuePair(&args[index], value);
                break;
            }
            case ARG_VECTOR: {
                Vec4* value = AcquireVectorPayload();
                value->x = ReadStreamFloat(stream);
                value->y = ReadStreamFloat(stream);
                value->z = ReadStreamFloat(stream);
                SetScriptValueVector(&args[index], value);
                break;
            }
            default:
                if (((type & ~ARG_LIST) >> 12) == (ARG_ENUM >> 12)) {
                    s32 value = ReadStreamS16(stream);
                    SetScriptValueInt(&args[index], value);
                }
                break;
            }
        }
        desc->loadCall(obj, argCount, args);
    } else if (flags & PROP_LOAD_FIELD) {
        u8* field;
        if (flags & PROP_IN_TARGET) {
            field = (u8*)desc->target(obj, PROPERTY_TARGET_WRITE) + desc->loader;
        } else {
            field = (u8*)obj + desc->loader;
        }
        switch (desc->type) {
        case ARG_BOOL:
            *field = ReadStreamU8(stream);
            break;
        case ARG_INT:
            *(s32*)field = ReadStreamS32(stream);
            break;
        case ARG_FLOAT:
            *(f32*)field = ReadStreamFloat(stream);
            break;
        case ARG_PAIR:
            ((f32*)field)[0] = ReadStreamFloat(stream);
            ((f32*)field)[1] = ReadStreamFloat(stream);
            break;
        case ARG_VECTOR:
        case ARG_QUADRATIC:
        case ARG_TRIPLE:
            ((f32*)field)[0] = ReadStreamFloat(stream);
            ((f32*)field)[1] = ReadStreamFloat(stream);
            ((f32*)field)[2] = ReadStreamFloat(stream);
            break;
        case ARG_VECTOR4:
        case ARG_RAMP_PROFILE:
            ((f32*)field)[0] = ReadStreamFloat(stream);
            ((f32*)field)[1] = ReadStreamFloat(stream);
            ((f32*)field)[2] = ReadStreamFloat(stream);
            ((f32*)field)[3] = ReadStreamFloat(stream);
            break;
        case ARG_COLOR:
            *(s32*)field = ReadStreamU32(stream);
            break;
        case ARG_MATRIX: {
            Vec4 angles;
            angles.x = ReadStreamFloat(stream);
            angles.y = ReadStreamFloat(stream);
            angles.z = ReadStreamFloat(stream);
            BuildRotationFromVector(&angles, (Mat3*)field);
            break;
        }
        case ARG_ID:
        case ARG_CLASS_KIND:
        case ARG_SOUND_ID:
        case ARG_LEVEL:
        case ARG_FUNCTION:
        case ARG_RESERVED_19:
        default:
            *(s32*)field = ReadStreamS16(stream);
            break;
        }
    } else {
        // The setter is given itself, or by its offset among the methods of the object's class.
        void* target;
        PropertySetterFn setter;
        if (flags & PROP_LOAD_FUNCTION) {
            setter = (PropertySetterFn)desc->loader;
            if (flags & PROP_IN_TARGET) {
                target = desc->target(obj, PROPERTY_TARGET_WRITE);
            } else {
                target = obj;
            }
        } else {
            setter = *(PropertySetterFn*)((u8*)((BaseObject*)obj)->desc + desc->loader);
            target = obj;
        }
        switch (desc->type) {
        case ARG_BOOL:
            setter(target, ReadStreamU8(stream));
            break;
        case ARG_INT:
            setter(target, ReadStreamS32(stream));
            break;
        case ARG_FLOAT:
            ((PropertyFloatSetterFn)setter)(target, ReadStreamFloat(stream));
            break;
        case ARG_PAIR: {
            f32 vec[2];
            vec[0] = ReadStreamFloat(stream);
            vec[1] = ReadStreamFloat(stream);
            ((PropertyPayloadSetterFn)setter)(target, vec);
            break;
        }
        case ARG_VECTOR:
        case ARG_QUADRATIC:
        case ARG_TRIPLE: {
            f32 vec[3];
            vec[0] = ReadStreamFloat(stream);
            vec[1] = ReadStreamFloat(stream);
            vec[2] = ReadStreamFloat(stream);
            ((PropertyPayloadSetterFn)setter)(target, vec);
            break;
        }
        case ARG_VECTOR4:
        case ARG_RAMP_PROFILE: {
            f32 vec[4];
            vec[0] = ReadStreamFloat(stream);
            vec[1] = ReadStreamFloat(stream);
            vec[2] = ReadStreamFloat(stream);
            vec[3] = ReadStreamFloat(stream);
            ((PropertyPayloadSetterFn)setter)(target, vec);
            break;
        }
        case ARG_COLOR: {
            Rgba color;
            color.word = ReadStreamU32(stream);
            ((PropertyPayloadSetterFn)setter)(target, &color);
            break;
        }
        case ARG_MATRIX: {
            Vec4 angles;
            Mat3 rotation;
            angles.x = ReadStreamFloat(stream);
            angles.y = ReadStreamFloat(stream);
            angles.z = ReadStreamFloat(stream);
            BuildRotationFromVector(&angles, &rotation);
            ((PropertyPayloadSetterFn)setter)(target, &rotation);
            break;
        }
        case ARG_ID:
        case ARG_CLASS_KIND:
        case ARG_SOUND_ID:
        case ARG_LEVEL:
        case ARG_RESERVED_16:
        case ARG_RESERVED_17:
            setter(target, ReadStreamS16(stream));
            break;
        default:
            setter(target, ReadStreamS16(stream));
            break;
        }
    }
}

// Reads an object's properties from the level data and sets them: each is the index of its descriptor and
// the value; a negative index ends them.
void ReadPropertyRecords(void* self, BufferedStream* stream)
{
    s32 index;
    while ((index = ReadStreamS16(stream)) >= 0) {
        ApplyPropertyRecord(self, &g_objectPropertyDescriptors[index], stream);
    }
}

// The index in World::keyedObjects of the object with this id, -1 if the world does not keep it there.
s32 GetKeyedObjectIndex(s32 id)
{
    s32 index = id - FIRST_KEYED_OBJECT_ID;
    return (index < 0 || index >= KEYED_OBJECT_COUNT) ? -1 : index;
}

// Reads the objects under parent (null for the level's top ones) from the level data: a count, then for each
// its class, id and script scope and the data its load method reads. The world's keyed objects are started
// but taken out of the scene: they are used as patterns to draw and listeners, not seen themselves.
void LoadChildObjects(World* self, PlacedObject* parent, BufferedStream* stream)
{
    s32 count = ReadStreamS16(stream);
    for (s32 i = 0; i < count; i++) {
        s32 classIndex = ReadStreamS16(stream);
        s32 id = ReadStreamS16(stream);
        s32 scriptId = ReadStreamS16(stream);
        BaseObject* object = CreateObject(classIndex, self, parent, id, scriptId);
        object->desc->load(object, stream);
        s32 keyedIndex = GetKeyedObjectIndex(id);
        if (keyedIndex >= 0) {
            self->keyedObjects[keyedIndex] = object;
            StartAndDetachObject(object);
        }
    }
}

// Gives a new object the default values of its class's properties.
void ApplyObjectClassDefaults(BaseObject* self)
{
    s32 classId = self->desc->head.id;
    s32 count = g_propertyRegistry.lists[classId].count;
    const PropertyEntry* entries = g_propertyRegistry.lists[classId].entries;
    for (s32 i = 0; i < count; i++) {
        PropertyDescriptor* prop = entries[i].prop;
        if (prop->flags & PROP_CLASS_DEFAULT) {
            // The descriptor holds the value as the level data would.
            BufferedStream stream(0, NULL, 0);
            OpenBufferedMemoryStream(&stream, sizeof(prop->value), prop->value);
            ApplyPropertyRecord(self, prop, &stream);
        }
    }
}
