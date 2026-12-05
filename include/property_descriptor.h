// SPDX-License-Identifier: CC0-1.0
// A property descriptor: one 0x20-byte record of g_objectPropertyDescriptors, which FillObjectPropertyTable fills at
// startup (src/main/object_host_functions.cpp). ApplyPropertyRecord reads a
// value of the record's type from a stream and stores it in the object at the record's offset,
// or hands it to the record's setter; ApplyObjectClassDefaults applies the
// records flagged 0x800 from the four bytes at +8. Written for this project from what retail's
// code does.
#ifndef PROPERTY_DESCRIPTOR_H
#define PROPERTY_DESCRIPTOR_H

#include "common.h"

struct ScriptValue;

// Returns the object that holds a property's field (PropertyDescriptor::target).
typedef void* (*PropertyTarget)(void* obj, s32 one);

struct PropertyDescriptor {
    s32 type;               // 0x00: the kind of value (ApplyPropertyRecord switches on it)
    u32 flags;              // 0x04: 0x800 a class default, read from value (ApplyObjectClassDefaults)
    union {
        u8 value[4];        // 0x08: the default value, read by its bytes
        s32 intValue;       // 0x08: as FillObjectPropertyTable stores an integer default
        f32 floatValue;     // 0x08: and a float default
    };
    union {
        void (*setter)(ScriptValue* ret, void* obj, s32 n, ScriptValue* args); // 0x0C: given the values read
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

// One property of a class in the registry (g_classPropertyLists): its id and its
// descriptor. A class's list is sorted by id; FindPropertyDescriptor binary-searches it.
struct PropertyEntry {
    s32 id;                         // 0x00
    PropertyDescriptor* prop;       // 0x04: in g_objectPropertyDescriptors
};

// A class's properties in the registry: how many, and the list.
struct PropertyList {
    s32 count;                      // 0x00
    const PropertyEntry* entries;   // 0x04
};

struct PropertyListTable { s32 f0; const PropertyList* lists; s32 f8; };
// The lists by class id, the record that names them, then the lists of values (each ending in
// 0x2000) that base_object.cpp reads from g_scriptEventPairs by g_scriptEventOffsets's offsets: a word-aligned array
// right after the record, so a part of the same object (an array of its own would be 8-aligned).
struct PropertyRegistry { PropertyList lists[148]; PropertyListTable table; s32 valueLists[49]; };

// The registry (property_registry.cpp defines it, in .rodata).
extern const PropertyRegistry g_classPropertyLists;

#endif
