// SPDX-License-Identifier: CC0-1.0
// A class descriptor (matching/tools/classes.py, matching/config/us/classes.tsv): the parent's descriptor, the class
// id, its flags, the size of its objects, then its N method slots, each its own method, one it
// inherits, or zero. The descriptors are in src/game/class_descriptors.cpp; g_classDescriptorTable
// (src/game/global_tables.cpp) lists them by class id.
#ifndef CLASS_DESCRIPTOR_H
#define CLASS_DESCRIPTOR_H

#include "common.h"
#include "fn_table.h"

template <int N> struct ClassDescriptor {
    // 0x00: the parent class's descriptor: a ClassDescriptor of the parent's own slot count, or the
    // ClassHead g_classRoot; D_00217380's own parent is 0. Their types differ, and a descriptor is a
    // brace-initialized aggregate, which in C++98 cannot take ClassHead as a base to give them one
    // type, so the 145 initializers that name a parent give it untyped rather than each through a
    // cast; the readers view it as BaseObjectDescriptor::parent (IsObjectOfKind) or
    // ClassHead::parent (IsClassOfKind).
    const void* parent;
    s32 id;                 // 0x04
    s32 flags;              // 0x08
    s32 size;               // 0x0C
    Fn_Table methods[N];    // 0x10
};

#endif
