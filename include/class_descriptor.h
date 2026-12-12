// SPDX-License-Identifier: CC0-1.0
// A class descriptor (matching/tools/classes.py, matching/config/us/classes.tsv): the parent's descriptor, the class
// id, its flags, the size of its objects, then its N method slots, each its own method, one it
// inherits, or zero. The descriptors are in src/game/class_descriptors.cpp; g_classDescriptorTable
// (src/game/global_tables.cpp) lists them by class id.
#ifndef CLASS_DESCRIPTOR_H
#define CLASS_DESCRIPTOR_H

#include "common.h"

typedef void (*Fn_Table)();

template <int N> struct ClassDescriptor {
    const void* parent;     // 0x00: the parent class's descriptor: a ClassDescriptor of the parent's own slot count, or the ClassHead g_classRoot; their types differ, so the initializers take it untyped (BaseObjectDescriptor::parent is the readers' view)
    s32 id;                 // 0x04
    s32 flags;              // 0x08
    s32 size;               // 0x0C
    Fn_Table methods[N];    // 0x10
};

#endif
