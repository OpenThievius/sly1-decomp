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
    s32 heldByPlayer;       // 1 while the player holds it (SetBarrelHeldByPlayer); its step method (StepBarrel) steers it upright only while 0
    f32 holdTime;           // the clock when heldByPlayer last changed; never read
    ObjectListLink listLink; // the link in the list (SetListLinkOffset gets the offset)
    f32 ringRadius;         // the radius of the ring round it the player circles
                            // (ChooseNearbyPlayerTarget; FindRingPointTowardCollider stands 70 out)
    s32 heldLimit;          // how many darts it holds at most (a thrown one past it makes the earliest let go)
    f32 maxHeightAbove;     // how far the player may be above it for it to be a leap target, 300.0 at set-up (ControlPlayerInAir)
};

typedef char check_Barrel[sizeof(Barrel) == 0x570 ? 1 : -1];

#endif
