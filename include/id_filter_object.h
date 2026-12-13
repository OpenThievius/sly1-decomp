// SPDX-License-Identifier: CC0-1.0
// Class 0x34 (descriptor g_idFilterObjectClass, 0x5B0 bytes), a collidable object that only some
// objects pass through: two lists of ids (object ids, then class ids) say which, and whether the
// lists name what it ignores or all it does not (its ignores-contact test,
// TestIdFilterIgnoresContact). At set-up it takes the placement of a child object
// (StartIdFilterObject, its start method) or finds an object by id, and its update method
// (UpdateIdFilterObject) hands that placement on to an object it keeps at +0x5A0. Written for this
// project from what retail's code does (matching/config/us/classes.tsv;
// src/game/placed_object.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset. The class adds no slot to 0x03's descriptor.
#ifndef ID_FILTER_OBJECT_H
#define ID_FILTER_OBJECT_H

#include "collider.h"

struct IdFilterObject : Collider {
    s32 acceptsListed;      // 0x550: 1 when the lists name what it ignores (TestIdFilterIgnoresContact), 0 when it ignores all but them
    ObjectIdList objectIds; // 0x554: object ids (AddIdFilterObjectId)
    ObjectIdList classIds;  // 0x568: class ids (AddIdFilterClassId)
    u8 pad57C[0x580 - 0x57C];
    s32 mode;               // 0x580: IdFilterMode: ID_FILTER_AT_POINT when pos holds a position taken from the
                            // one child, ID_FILTER_AT_FOUND when found holds the object that was found by id
    u8 pad584[0x590 - 0x584];
    union {
        s32 id;             // 0x590: -1 at set-up, then the id to find
        PlacedObject* found; // 0x590: the object found by that id (mode 2)
        Vec4 pos;           // 0x590: the child's placement in this object's frame (mode 1)
    };
    PlacedObject* pendingTarget;     // 0x5A0: the object the update method sets the placement of, then keeps in placedTarget
    PlacedObject* placedTarget;      // 0x5A4
    u8 pad5A8[0x5B0 - 0x5A8];
};

typedef char check_IdFilterObject[sizeof(IdFilterObject) == 0x5B0 ? 1 : -1];

// IdFilterObject::mode: where the filter puts the objects it catches.
enum IdFilterMode {
    ID_FILTER_INACTIVE = 0,
    ID_FILTER_AT_POINT = 1,  // at its own position, taken from a point child
    ID_FILTER_AT_FOUND = 2,  // at the position of the object its id names
};

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitIdFilterObject(IdFilterObject* self);                      // class 0x34's init method
void CopyIdFilterObject(IdFilterObject* self, IdFilterObject* src); // class 0x34's copy method
void StartIdFilterObject(IdFilterObject* self);                     // class 0x34's start method
void UpdateIdFilterObject(IdFilterObject* self, f32 dt);            // class 0x34's update method
s32 TestIdFilterIgnoresContact(IdFilterObject* self, Collider* key); // class 0x34's ignores-contact test
void AddIdFilterObjectId(IdFilterObject* self, s32 id);             // the first list's add
void AddIdFilterClassId(IdFilterObject* self, s32 id);              // the second list's add

#endif
