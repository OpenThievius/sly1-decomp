// SPDX-License-Identifier: CC0-1.0
// Class 0x53 (descriptor g_objectGroupClass, 0x2F0 bytes, flags 0x101), a group of placed objects: it
// holds the cells of the objects it loaded (their class ids and their own data come from the
// level stream, LoadObjectGroup). Written for this project from what the game's code does
// (docs/DISC.md "Objects").
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its offset. The group creates class 0x65 objects (CreateTypedRecord with their id);
// those are another family's and stay untyped here.
#ifndef OBJECT_GROUP_H
#define OBJECT_GROUP_H

#include "placed_object.h"
struct LoadStream;
struct ObjectGroup;

struct LoadStream;  // the level stream an object is loaded from

// A cell of ObjectGroup::cells (16 bytes from the front heap, linked at +8): the object it
// stands for and the group's id; the object's alias (BaseObject::alias) points back at it.
struct GroupCell {
    PlacedObject* node;
    s32 id;                 // the group's id
    GroupCell* next;        // the list's link
    GroupCell* prev;
};

// Two words CopyObjectGroup keeps across the copy of the common fields.
struct ObjectGroupKeptWords {
    u32 first;
    u32 second;
};

// 0x53: a list of cells that point at the loaded objects (LoadObjectGroup fills it; copying
// (CopyObjectGroup) makes new cells that point at the copy's objects).
struct ObjectGroup : PlacedObject {
    ObjectList cells;          // the cells (GroupCell), linked at GroupCell::next
    ObjectGroupKeptWords kept; // restored after the common copy
    u8 reserved[12];
};

typedef char check_ObjectGroup[sizeof(ObjectGroup) == 0x2F0 ? 1 : -1];

#endif
