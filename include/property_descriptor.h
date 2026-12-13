// SPDX-License-Identifier: CC0-1.0
// A property descriptor: one 0x20-byte record of g_objectPropertyDescriptors, which FillObjectPropertyTable fills at
// startup (src/game/object_host_functions.cpp). ApplyPropertyRecord reads a
// value of the record's type from a stream and stores it in the object at the record's offset,
// or hands it to the record's setter; ApplyObjectClassDefaults applies the
// records flagged 0x800 from the four bytes at +8. Written for this project from what the game's
// code does.
#ifndef PROPERTY_DESCRIPTOR_H
#define PROPERTY_DESCRIPTOR_H

#include "common.h"

struct ScriptValue;

// Returns the object that holds a property's field (PropertyDescriptor::target).
typedef void* (*PropertyTarget)(void* obj, s32 one);

// A property's type (PropertyDescriptor::type), which is also the kind StoreScriptArguments
// reads a script argument as (a descriptor's first word serves as its one-entry kind array): it
// converts or copies by kind and never checks the value's tag. A kind array's 0 past its arguments is padding.
enum ScriptArgKind {
    ARG_BOOL = 0,           // the value's word
    ARG_FLOAT = 1,          // converted to a float
    ARG_VECTOR = 2,         // a 16-byte vector (tag 0x16), copied from the payload
    ARG_VECTOR4_A = 3,      // four floats as loaded (ApplyPropertyRecord) [inference: no reader names it]
    ARG_MATRIX = 4,         // a 3x3 matrix, copied from the payload (loaded as three angles)
    ARG_INT = 5,            // converted to an int (as are 6..8, 14..17 and 0x14)
    ARG_ID = 6,             // an object or event id
    ARG_CLASS_KIND = 7,     // a class kind (IsObjectOfKind)
    ARG_QUADRATIC = 9,      // three curve coefficients in 16 bytes (tag 0x18), copied from the payload: SetAimYawCurve, SetPositionSpring, BlendQuad fields
    ARG_PAIR = 10,          // two floats, copied from the payload
    ARG_TRIPLE = 11,        // three floats, copied from the payload
    ARG_RAMP_PROFILE = 12,  // a RampProfile's four floats, loaded only (SetPositionRamp, SetRotationRamp, Camera::fieldOfViewRamp); scripts' reads and writes fall to the default case
    ARG_NONE = 13,          // no script value; a raw word when loaded
    ARG_SOUND_ID = 14,      // a sound id
    ARG_LEVEL = 15,         // a level index (the save-progress queries) [inference]
    ARG_FUNCTION = 18,      // a script function's result, whatever it gives (the PROP_CALLABLE entries) [inference]
    ARG_PROPERTY_ID = 0x14, // an extra property's id
    ARG_WORD = 0x1000,      // a flag or message word, the value's word; the low bits tell which set [inference]
    ARG_OBJECT = 0x2000,    // an object pointer, the value's word; the low bits are the object's class id
    ARG_LIST = -0x7FFFFFFF - 1 // the sign bit: a list of the kind in the other bits, which the getter fills
};

// PropertyDescriptor::flags: how scripts read the property, how they write it, how a level file's
// record loads it (ApplyPropertyRecord), and where its field lives.
enum PropertyFlag {
    PROP_CALLABLE = 0x1,        // reading gives a host function (tag 0x21, ScriptHostCall) binding method to the object (argCount arguments)
    PROP_GET_FIELD = 0x2,       // reading loads the field at getter's offset
    PROP_GET_FUNCTION = 0x4,    // reading calls getter as a function (otherwise a method slot at getter)
    PROP_SET_FIELD = 0x10,      // writing stores at putter's offset
    PROP_SET_FUNCTION = 0x20,   // writing calls putter as a function (otherwise a method slot at putter)
    PROP_SET_METHOD = 0x40,     // writing goes through the method slot at putter: the four entries with it name slots 29, 30, 33 and 47 (putter 0x84, 0x88, 0x94, 0xCC); WritePropertyValue does not test it, taking any putter without 0x10 or 0x20 as a slot
    PROP_LOAD_FIELD = 0x80,     // loading stores at offset
    PROP_LOAD_FUNCTION = 0x100, // loading calls offset as a function (otherwise a method slot at offset)
    PROP_LOAD_CALL = 0x400,     // loading reads argCount values and calls setter as a script function
    PROP_CLASS_DEFAULT = 0x800, // a class default: value applied by ApplyObjectClassDefaults
    PROP_IN_TARGET = 0x1000     // the field is in the object target gives, not in the object itself
};

struct PropertyDescriptor {
    s32 type;               // 0x00: the kind of value (ApplyPropertyRecord switches on it)
    u32 flags;              // 0x04: 0x800 a class default, read from value (ApplyObjectClassDefaults)
    union {
        u8 value[4];        // 0x08: the default value, read by its bytes
        s32 intValue;       // 0x08: as FillObjectPropertyTable stores an integer default
        f32 floatValue;     // 0x08: and a float default
    };
    union {
        ScriptValue (*setter)(void* obj, s32 n, ScriptValue* args); // 0x0C: given the values read
        sptr getter;        // 0x0C: when read (ReadPropertyValue): the field's offset (flags 2), the
                            // getter's offset in the object's table, or (flags 4) the getter
    };
    sptr method;            // 0x10: the function a callable reference calls (flags 1): ReadPropertyValue
                            // (ReadPropertyValue) keeps it with argCount and the object; the flag-1
                            // records FillObjectPropertyTable fills hold script functions here
    union {
        s32 argCount;       // 0x14: how many values the setter takes
        sptr putter;        // 0x14: when written (WritePropertyValue): the field's offset (flags 0x10),
                            // the setter's offset in the object's table, or (flags 0x20) the setter
    };
    sptr offset;            // 0x18: of the field (or of the method slot) in the target
    PropertyTarget target;  // 0x1C: the object holding the field, when set
};

typedef char check_PropertyDescriptor[sizeof(PropertyDescriptor) == 0x20 ? 1 : -1];

// The 1,179 descriptors FillObjectPropertyTable fills at startup (object_host_functions.cpp
// defines them); the registry's lists point into them.
extern PropertyDescriptor g_objectPropertyDescriptors[1179];

// One property of a class in the registry (g_classPropertyLists): its id and its descriptor. The id
// is the key a script passes (DispatchScriptObjectProperty's second argument, read as an int;
// [inference] a name's key) to GetObjectProperty and UpdateObjectProperty: below
// PROPERTY_EXTRA_ID_FIRST (0x495); a key at or above it is one of the object's own keyed values. A
// class's list holds every entry of its parent's and its own, sorted by id (FindPropertyDescriptor
// binary-searches it); the one exception is class 0x7D, whose list has class 0x01's entries and its
// own but not class 0x02's. A descriptor serves one id; one id names different descriptors only in
// classes neither of which descends from the other. A level's records name a descriptor by its
// index in g_objectPropertyDescriptors instead (ReadPropertyRecords), not by id.
struct PropertyEntry {
    s32 id;                         // 0x00
    PropertyDescriptor* prop;       // 0x04: in g_objectPropertyDescriptors
};

// A class's properties in the registry: how many, and the list.
struct PropertyList {
    s32 count;                      // 0x00
    const PropertyEntry* entries;   // 0x04
};

// The record after the lists: its middle word points at them; nothing reads the record.
struct PropertyListTable { s32 f0; const PropertyList* lists; s32 f8; };
// The lists by class id, the record that names them, then each script event's argument kinds (a
// ScriptArgKind per argument; one unread word follows each list) that TriggerScriptEvent hands to BuildScriptListFromValues: g_classPropertyLists.scriptEventArgKinds by g_scriptEventArgKindOffsets, a word-aligned array
// right after the record, so a part of the same object (an array of its own would be 8-aligned).
struct PropertyRegistry { PropertyList lists[148]; PropertyListTable table; s32 scriptEventArgKinds[49]; };

// The registry (property_registry.cpp defines it, in .rodata).
extern const PropertyRegistry g_classPropertyLists;

#endif
