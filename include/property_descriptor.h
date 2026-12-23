// SPDX-License-Identifier: CC0-1.0
// The descriptors of the properties that scripts read and write and level files load
// (g_objectPropertyDescriptors, by ObjectProperty) and the lists of them each class has.
#ifndef PROPERTY_DESCRIPTOR_H
#define PROPERTY_DESCRIPTOR_H

#include "common.h"

struct ScriptValue;

// Returns the object that holds a property's field; forWrite is set when the caller will change it.
typedef void* (*PropertyTargetFn)(void* obj, s32 forWrite);
#define PROPERTY_TARGET_READ 0
#define PROPERTY_TARGET_WRITE 1

// A property's setter, a function or a method slot, called as the type of its value wants: stores the value in
// the object, or in the target its PropertyTargetFn returns.
typedef void (*PropertySetterFn)(void* obj, s32 value);
typedef void (*PropertyFloatSetterFn)(void* obj, f32 value);
typedef void (*PropertyPayloadSetterFn)(void* obj, void* payload);  // of the kinds with a payload, and of ARG_OBJECT

// The kind of a property's value (PropertyDescriptor::type) and of a script function's argument
// (StoreScriptArguments).
enum ScriptArgKind {
    ARG_BOOL = 0,
    ARG_FLOAT = 1,
    ARG_VECTOR = 2,         // a Vec4, three floats in a level file
    ARG_VECTOR4 = 3,        // four floats, loaded only
    ARG_MATRIX = 4,         // a Mat3, three angles in a level file
    ARG_INT = 5,
    ARG_ID = 6,             // an object's or event's id, or another key
    ARG_CLASS_KIND = 7,     // a ClassId
    ARG_RESERVED_8 = 8,     // the reserved kinds: ints that no property has
    ARG_QUADRATIC = 9,      // the three coefficients of a quadratic curve, 16 bytes
    ARG_PAIR = 10,          // two floats, mostly a range
    ARG_TRIPLE = 11,        // three floats
    ARG_RAMP_PROFILE = 12,  // a RampProfile, loaded only
    ARG_COLOR = 13,         // an Rgba, loaded only
    ARG_SOUND_ID = 14,
    ARG_LEVEL = 15,         // a level's id
    ARG_RESERVED_16 = 16,
    ARG_RESERVED_17 = 17,
    ARG_FUNCTION = 18,      // a script function that returns nothing
    ARG_RESERVED_19 = 19,
    ARG_PROPERTY_ID = 20,   // a custom property's id
    ARG_ENUM = 0x1000,      // a value or flags of an enumeration, which the low bits name (ScriptEnumKind)
    ARG_OBJECT = 0x2000,    // a pointer to an object of the class in the low bits, a ClassId
    ARG_LIST = -0x7FFFFFFF - 1 // the sign bit: a list of values of the kind in the other bits
};

// PropertyDescriptor::flags: how scripts read the property (GET), how they write it (SET), how a
// level file's record loads it (LOAD), and where its field is. Without FIELD or FUNCTION the access
// goes through the method at an offset in the object's class descriptor.
enum PropertyFlag {
    PROP_CALLABLE = 0x1,        // reading returns a function the script can call: method on the object
    PROP_GET_FIELD = 0x2,       // getter is the field's offset
    PROP_GET_FUNCTION = 0x4,    // getter is a function
    PROP_SET_FIELD = 0x10,      // putter is the field's offset
    PROP_SET_FUNCTION = 0x20,   // putter is a function
    PROP_SET_METHOD = 0x40,     // putter is a method slot's offset
    PROP_LOAD_FIELD = 0x80,     // loader is the field's offset
    PROP_LOAD_FUNCTION = 0x100, // loader is a function
    PROP_LOAD_CALL = 0x400,     // the record holds argCount values, given to loadCall as script values
    PROP_CLASS_DEFAULT = 0x800, // a new object starts with value (ApplyObjectClassDefaults)
    PROP_IN_TARGET = 0x1000     // the field is in the object that target returns
};

struct PropertyDescriptor {
    s32 type;                   // ScriptArgKind
    u32 flags;                  // PropertyFlag bits, which say what the words below hold
    union {
        u8 value[4];            // the class default, as a level file's record holds it
        s32 intValue;
        f32 floatValue;
    };
    union {
        ScriptValue (*loadCall)(void* obj, s32 n, ScriptValue* args);
        sptr getter;
    };
    sptr method;
    union {
        s32 argCount;           // the arguments of method or loadCall
        sptr putter;
    };
    sptr loader;
    PropertyTargetFn target;
};

typedef char check_PropertyDescriptor[sizeof(PropertyDescriptor) == 0x20 ? 1 : -1];

// One property in a class's list: the id is the key a script passes (GetObjectProperty,
// UpdateObjectProperty), below PROPERTY_CUSTOM_ID_FIRST; ids from there up are the custom properties
// scripts give an object. An id is a property's name: classes that are not related can each have a
// property of the same id. A level file names a descriptor by its index (an ObjectProperty) instead.
struct PropertyEntry {
    s32 id;
    PropertyDescriptor* prop;       // in g_objectPropertyDescriptors
};

// A class's properties, its parents' among them, sorted by id (FindPropertyDescriptor).
struct PropertyList {
    s32 count;
    const PropertyEntry* entries;
};

// One property list per class id (class_id.h), CLASS_STATE_WALKER_METHODS the last.
#define PROPERTY_LIST_COUNT 148
#define SCRIPT_EVENT_ARG_KIND_COUNT 50

struct PropertyRegistry {
    PropertyList lists[PROPERTY_LIST_COUNT];    // by class id
    s32 reserved;
    const PropertyList* allLists;               // unused
    // Each script event's argument kinds (ScriptArgKind), the object that raises it first;
    // g_scriptEventArgKindOffsets says where each event's start.
    s32 eventArgKinds[SCRIPT_EVENT_ARG_KIND_COUNT];
};

#endif
