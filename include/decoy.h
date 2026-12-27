// SPDX-License-Identifier: CC0-1.0
// The decoy, a cutout of Sly that the Decoy power-up sets out (Player::decoy). Guards that see it attack it
// instead of him. It goes away when its hits run out, when Sly hits it or leaves it behind, or when he
// selects another power-up.
#ifndef DECOY_H
#define DECOY_H

#include "collider.h"

struct TriggeredEffect; // triggered_effect.h

struct Decoy : Collider {
    s32 hitsLeft;
    BodyContact* contacts;  // what touched it this frame
    TriggeredEffect* spentEffect; // goes off when the decoy goes away
};

typedef char check_Decoy[sizeof(Decoy) == 0x560 ? 1 : -1];

#endif
