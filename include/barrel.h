// SPDX-License-Identifier: CC0-1.0
// Barrel: the barrel Sly hides in. He leaps into it from near by (PLAYER_CONTEXT_MODE_BARREL) and
// walks about inside; a hit then only knocks him out of it, a searchlight ignores him while he
// stands still, and darts stick in it. The barrels are kept in a list of their own (g_barrelList).
#ifndef BARREL_H
#define BARREL_H

#include "collider.h"

struct Barrel : Collider {
    s32 heldByPlayer;       // 1 while the player is in it (SetBarrelHeldByPlayer); StepBarrel keeps it upright only while 0
    f32 heldChangeTime;     // when heldByPlayer last changed; unused
    ObjectListLink listLink; // in g_barrelList
    f32 ringRadius;         // the radius of the ring around it the player circles (ChooseNearbyPlayerTarget)
    s32 maxDarts;           // the darts it holds; one more makes the earliest let go
    f32 maxHeightAbove;     // how far above it the player may be to leap into it, 300 at set-up
};

typedef char check_Barrel[sizeof(Barrel) == 0x570 ? 1 : -1];

#endif
