// SPDX-License-Identifier: CC0-1.0
// Class 0x4E (descriptor g_lookupObjectClass, 0x320 bytes), a placed object that looks up another
// object by id (StartLookupObject finds it in its level and keeps it in one of two fields by the
// kind of object it is). Written for this project from what retail's code does
// (matching/config/us/classes.tsv).
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its retail offset.
#ifndef LOOKUP_OBJECT_H
#define LOOKUP_OBJECT_H

#include "placed_object.h"

// 0x4E: the id at 0x2D0 (-1 for none), the objects found by it, and the camera placement a
// value camera controller (kind 7, UpdateValueCameraController) takes from it while
// PushObjectCameraController has pushed one for it.
struct LookupObject : PlacedObject {
    s32 id;                 // 0x2D0: -1 for none
    BaseObject* lookPoint;  // 0x2D4: the object found when it is of class 0x7E (a point); the camera looks at its position
    PlacedObject* lookObject; // 0x2D8: the object found when its descriptor has flag 0x1 (placed); the camera looks at it first
    u8 pad2DC[0x2E0 - 0x2DC];
    Vec4 anchor;            // 0x2E0: the camera's place in this object's frame
    Vec4 forwardHint;       // 0x2F0: the look direction (in this object's frame) when nothing was found
    Vec4 upHint;            // 0x300: the up hint that goes with forwardHint
    s32 cameraPushed;       // 0x310: nonzero while its camera controller is pushed (PushObjectCameraController, RemoveObjectCameraController)
    u8 pad314[0x320 - 0x314];
};

typedef char check_LookupObject[sizeof(LookupObject) == 0x320 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitLookupObject(LookupObject* self);                       // class 0x4E's init method
void StartLookupObject(LookupObject* self);                      // class 0x4E's start method

#endif
