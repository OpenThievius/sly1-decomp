// SPDX-License-Identifier: CC0-1.0
// Class 0x53 (descriptor g_objectGroupClass, 0x2F0 bytes, flags 0x101), a group of placed objects: it
// holds the cells of the objects it loaded (their class ids and their own data come from the
// level stream, LoadObjectGroup). Written for this project from what retail's code does
// (matching/config/us/classes.tsv, docs/DISC.md "Objects").
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its retail offset. The group creates class 0x65 objects (CreateTypedRecord with their id);
// those are another family's and stay untyped here.
#ifndef OBJECT_GROUP_H
#define OBJECT_GROUP_H

#include "placed_object.h"
struct LoadStream;
struct ObjectGroup;

struct LoadStream;  // the level stream an object is loaded from

// An intrusive list head (SetListLinkOffset sets its element size, ClearList empties it):
// the first cell, the last, the offset of the link inside a cell.
struct GroupList {
    u32 first;              // 0x00
    u32 second;             // 0x04
    u32 third;              // 0x08
};

// A cell of ObjectGroup::cells (16 bytes from the front heap, linked at +8): the object it
// stands for and the group's id; the object's alias (BaseObject::alias) points back at it.
struct GroupCell {
    PlacedObject* node;     // 0x00
    s32 id;                 // 0x04: the group's id
    GroupCell* next;        // 0x08: the list's link
    GroupCell* prev;        // 0x0C
};

// Two words CopyObjectGroup keeps across the copy of the common fields.
struct ObjectGroupKeptWords {
    u32 first;
    u32 second;
};

// 0x53: a list of cells that point at the loaded objects (LoadObjectGroup fills it; copying
// (CopyObjectGroup) makes new cells that point at the copy's objects).
struct ObjectGroup : PlacedObject {
    GroupList cells;           // 0x2D0
    ObjectGroupKeptWords kept; // 0x2DC: restored after the common copy
    u8 pad2E4[0x2F0 - 0x2E4];
};

typedef char check_ObjectGroup[sizeof(ObjectGroup) == 0x2F0 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitObjectGroup(ObjectGroup* self);                       // class 0x53's init method
void LoadObjectGroup(ObjectGroup* self, LoadStream* rd);       // class 0x53's load method
void CopyObjectGroup(ObjectGroup* self, ObjectGroup* src);     // class 0x53's copy method
void StartObjectGroup(ObjectGroup* self);                      // class 0x53's start method

#endif
