// SPDX-License-Identifier: CC0-1.0
// Class 0x87 (descriptor g_idLookupObjectClass, 0x68 bytes), a direct child of 0x01. Written for this
// project from what retail's code does (matching/config/us/classes.tsv). Fields follow the parent's
// 0x34 bytes; pads keep each at its retail offset.
#ifndef ID_LOOKUP_OBJECT_H
#define ID_LOOKUP_OBJECT_H

#include "base_object.h"

struct PlacedObject;

// A growing list of s32 (ResolveLookupIds appends to it).
struct FoundList {
    u8 pad0[8];
    s32 count;              // 0x08
    union {
        BaseObject** items; // 0x0C
        PlacedObject** objects; // (MergeObjectGroupMembers, RegisterObjectGroup, UnregisterObjectGroup)
    };
};

// 0x87: eight item ids (count at 0x34); ResolveLookupIds (its start method) looks each up in the
// level object (+0x14) and keeps the hits in its own list.
struct IdLookupObject : BaseObject {
    s32 idCount;            // 0x34
    s32 ids[8];             // 0x38
    FoundList found;        // 0x58..0x68
};

typedef char check_IdLookupObject[sizeof(IdLookupObject) == 0x68 ? 1 : -1];

void ResolveLookupIds(IdLookupObject* self);   // start method

#endif
