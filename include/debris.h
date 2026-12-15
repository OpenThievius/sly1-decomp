// SPDX-License-Identifier: CC0-1.0
// Class 0x27 (descriptor g_debrisClass, 0x570 bytes): debris, the pieces a breakable flings out when
// it breaks open (a masked collider releasing the children it held, HandleMaskedColliderActivation)
// or an explosive scatters when it blows (DetonateExplosive). A collision object with three states:
// 0 until released, 1 while it flies and tumbles, and 2, fading out, once it has been at rest two
// frames or its time limit has passed (SetDebrisState sets the state, its update method UpdateDebris
// runs it). Written for this project from what the game's code does.
#ifndef DEBRIS_H
#define DEBRIS_H

#include "collider.h"

struct MaskedCollider;  // masked_collider.h

struct Debris : Collider {
    s32 state;              // 0 until released, 1 flying, 2 fading out; SetDebrisState sets it
    f32 stamp;              // the clock when the state changed (g_gameTime)
    f32 limit;              // how long state 1 lasts at most (10 by default)
    f32 param;              // the fade-out time handed to FadeOutPlacedObject when the state becomes 2 (1.5 by default)
    MaskedCollider* holder; // the masked collider that held it, or none (AttachMaskedColliderChildren)
    s32 acceptAll;          // set, it ignores even other debris (TestDebrisIgnoresContact)
    u8 reserved[8];
};

typedef char check_Debris[sizeof(Debris) == 0x570 ? 1 : -1];

#endif
