// SPDX-License-Identifier: CC0-1.0
// Class 0x3A (descriptor g_listedCollisionPartClass, 0x570 bytes), a part with collision that is kept in a list
// of its own (the one at g_partList, linked at +0x558). Written for this project from what
// retail's code does (matching/config/us/classes.tsv; src/game/target_lists.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset.
#ifndef LISTED_COLLISION_PART_H
#define LISTED_COLLISION_PART_H

#include "collider.h"
struct BufferedStream;

// 0x3A: its register method appends it to the list (AppendToList), its unregister method removes
// it (RemoveFromList), its copy method keeps the link across the copy.
struct ListedCollisionPart : Collider {
    s32 heldByPlayer;       // 0x550: 1 while the player holds it (SetPartHeldByPlayer); its step method (StepListedCollisionPart) steers it upright only while 0
    f32 holdTime;           // 0x554: the clock when heldByPlayer last changed
    ObjectListLink listLink; // 0x558: the link in the list (SetListLinkOffset gets the offset)
    f32 ringRadius;         // 0x560: the radius of the ring round it the player circles
                            // (ChooseNearbyPlayerTarget; FindRingPointTowardCollider stands 70 out)
    s32 heldLimit;          // 0x564: how many pooled children it holds at most (a thrown one past it makes the earliest let go)
    f32 maxHeightAbove;     // 0x568: how far the player may be above it for it to be a leap target, 300.0 at set-up (ControlPlayerInAir)
    u8 pad56C[0x570 - 0x56C];
};

typedef char check_ListedCollisionPart[sizeof(ListedCollisionPart) == 0x570 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitListedCollisionPart(ListedCollisionPart* self);                       // class 0x3A's init method
void AddToPartList(ListedCollisionPart* self);                                 // class 0x3A's register method
void RemoveFromPartList(ListedCollisionPart* self);                            // class 0x3A's unregister method
void CopyKeepingListLink(ListedCollisionPart* self, ListedCollisionPart* src); // class 0x3A's copy method
void LoadListedCollisionPart(ListedCollisionPart* self, BufferedStream* stream); // class 0x3A's load method
void StepListedCollisionPart(ListedCollisionPart* self, f32 t);                // class 0x3A's step method
s32 TestListedCollisionPartIgnoresContact(Collider* self, Collider* other);    // class 0x3A's ignores-contact test

#endif
