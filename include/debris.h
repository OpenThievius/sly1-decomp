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

// The masked collider that held the piece (Debris::holder, set by AttachMaskedColliderChildren), as
// TestDebrisIgnoresContact reads it.
struct DebrisHolder {
    u8 pad0[0x694];
    s32 allowsDebrisContacts; // 0x694: set, the debris it held ignore every other debris piece (TestDebrisIgnoresContact)
};

struct Debris : Collider {
    s32 state;              // 0x550: 0 until released, 1 flying, 2 fading out; SetDebrisState sets it
    f32 stamp;              // 0x554: the clock when the state changed (g_gameTime)
    f32 limit;              // 0x558: how long state 1 lasts at most (10 by default)
    f32 param;              // 0x55C: the fade-out time handed to FadeOutPlacedObject when the state becomes 2 (1.5 by default)
    DebrisHolder* holder;   // 0x560: the masked collider that held it, or none (AttachMaskedColliderChildren)
    s32 acceptAll;          // 0x564: set, it ignores even other debris (TestDebrisIgnoresContact)
    u8 pad568[0x570 - 0x568];
};

typedef char check_Debris[sizeof(Debris) == 0x570 ? 1 : -1];

void HandleDebrisNotification(Debris* self, s32 kind, void* msg);     // notification handler
void UpdateDebris(Debris* self, f32 dt);                              // update
s32 TestDebrisIgnoresContact(Debris* self, Collider* other);          // contact-ignore test
void SetDebrisState(Debris* self, s32 state);                              // sets the state

#endif
