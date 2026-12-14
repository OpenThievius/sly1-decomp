// SPDX-License-Identifier: CC0-1.0
// Class 0x3A (descriptor g_barrelClass, 0x570 bytes), the barrel Sly leaps into and walks in: the
// leap's target (ControlPlayerInAir) for PLAYER_CONTEXT_MODE_BARREL, which takes and drops it
// (SetBarrelHeldByPlayer); a hit then only knocks him out of it, a searchlight ignores him standing
// still in it, and darts (class 0x46) stick in it. The game's barrel is named after that mode
// [inference: the mode's name and its barrel sounds]. The barrels are kept in a list of their
// own (g_barrelList, linked at +0x558). Written for this project from what the game's code does
// (src/game/target_lists.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its offset.
#ifndef BARREL_H
#define BARREL_H

#include "collider.h"
struct BufferedStream;

// 0x3A: its register method appends it to the list (AppendToList), its unregister method removes
// it (RemoveFromList), its copy method keeps the link across the copy.
struct Barrel : Collider {
    s32 heldByPlayer;       // 0x550: 1 while the player holds it (SetBarrelHeldByPlayer); its step method (StepBarrel) steers it upright only while 0
    f32 holdTime;           // 0x554: the clock when heldByPlayer last changed; never read
    ObjectListLink listLink; // 0x558: the link in the list (SetListLinkOffset gets the offset)
    f32 ringRadius;         // 0x560: the radius of the ring round it the player circles
                            // (ChooseNearbyPlayerTarget; FindRingPointTowardCollider stands 70 out)
    s32 heldLimit;          // 0x564: how many darts it holds at most (a thrown one past it makes the earliest let go)
    f32 maxHeightAbove;     // 0x568: how far the player may be above it for it to be a leap target, 300.0 at set-up (ControlPlayerInAir)
    u8 pad56C[0x570 - 0x56C];
};

typedef char check_Barrel[sizeof(Barrel) == 0x570 ? 1 : -1];

// The methods; a slot's function takes its class's object.
void InitBarrel(Barrel* self);                                  // class 0x3A's init method
void AddToBarrelList(Barrel* self);                             // class 0x3A's register method
void RemoveFromBarrelList(Barrel* self);                        // class 0x3A's unregister method
void CopyKeepingListLink(Barrel* self, Barrel* src);            // class 0x3A's copy method
void LoadBarrel(Barrel* self, BufferedStream* stream);          // class 0x3A's load method
void StepBarrel(Barrel* self, f32 t);                           // class 0x3A's step method
s32 TestBarrelIgnoresContact(Collider* self, Collider* other);  // class 0x3A's ignores-contact test

#endif
