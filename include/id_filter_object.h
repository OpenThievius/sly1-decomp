// SPDX-License-Identifier: CC0-1.0
// Class 0x34 (descriptor g_idFilterObjectClass, 0x5B0 bytes), a collidable object that only reacts to some
// objects: two lists of ids (object ids, then class ids) say which, and whether the lists are
// what it accepts or what it leaves out (slot 56, TestIdFilterMatch, answers for an object). At set-up
// it takes the placement of a child object (StartIdFilterObject, slot 16) or finds an object by id,
// and slot 17 (UpdateIdFilterObject) hands that placement on to an object it keeps at +0x5A0. Written
// for this project from what retail's code does (config/us/classes.tsv;
// src/main/placed_object.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset. The class adds no slot to 0x03's descriptor.
#ifndef ID_FILTER_OBJECT_H
#define ID_FILTER_OBJECT_H

#include "collider.h"

struct IdFilterObject : Collider {
    s32 acceptsListed;      // 0x550: 1 when the lists name what it reacts to, 0 when they name what it leaves out
    ObjectIdList objectIds;        // 0x554: object ids (AddIdFilterObjectId)
    ObjectIdList classIds;        // 0x568: class ids (AddIdFilterClassId)
    u8 pad57C[0x580 - 0x57C];
    s32 mode;               // 0x580: 1 when f590 holds a position taken from the one child, 2 when it holds the
                            // object that was found by id
    u8 pad584[0x590 - 0x584];
    union {
        s32 id;             // 0x590: -1 at set-up, then the id to find
        PlacedObject* found;         // 0x590: the object found by that id (mode 2)
        Vec4 pos;          // 0x590: the child's placement in this object's frame (mode 1)
    };
    PlacedObject* pendingTarget;     // 0x5A0: the object slot 17 sets the placement of, then keeps in f5A4
    PlacedObject* placedTarget;      // 0x5A4
    u8 pad5A8[0x5B0 - 0x5A8];
};

typedef char check_IdFilterObject[sizeof(IdFilterObject) == 0x5B0 ? 1 : -1];

// The methods (config/us/classes.tsv); a slot's function takes its class's object.
void InitIdFilterObject(IdFilterObject* self);                      // 0x34 slot 0
void CopyIdFilterObject(IdFilterObject* self, IdFilterObject* src);                      // 0x34 slot 9
void StartIdFilterObject(IdFilterObject* self);                      // 0x34 slot 16
void UpdateIdFilterObject(IdFilterObject* self, f32 dt);                      // 0x34 slot 17
s32 TestIdFilterMatch(IdFilterObject* self, Collider* key);             // 0x34 slot 56
void AddIdFilterObjectId(IdFilterObject* self, s32 id);              // the first list's add
void AddIdFilterClassId(IdFilterObject* self, s32 id);              // the second list's add

#endif
