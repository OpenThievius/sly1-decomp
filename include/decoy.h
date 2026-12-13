// SPDX-License-Identifier: CC0-1.0
// Class 0x4C (descriptor g_decoyClass, 0x560 bytes), the Decoy power-up's cutout of Sly
// (Player::decoy, link 0x151; its own link 0x152 and the player's decoy clip 0x153 follow it).
// PLAYER_STATE_DECOY puts it under Sly and out of the world, and the decoy clip sets it out (no
// parent, attached) [inference: decoyAnim's script]. Set out, it rights itself (StepDecoy), guards
// that see it go after it (SetAgentDecoyTarget) and hit it with their attack parts
// (CollideAgentWithObject), and it goes away when its hits run out (a bump counts as one hit),
// when Sly hits it, when he goes more than DECOY_RELEASE_DISTANCE away, or when another power-up
// is selected (TakeDecoyHit). Written for this project from what retail's code does
// (matching/config/us/classes.tsv; src/game/power_up.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset.
#ifndef DECOY_H
#define DECOY_H

#include "collider.h"
struct MemberObject;    // transform_object.h

struct Decoy : Collider {
    s32 hitsLeft;           // 0x550: the hits it takes before it goes away; TakeDecoyHit counts it down
    BodyContact* contacts;  // 0x554: a chain of pooled contacts (FreePooledContactChain): what touched it this frame
    MemberObject* spentListener; // 0x558: link 0x152; sent an empty message when the decoy goes away (TakeDecoyHit)
    u8 pad55C[0x560 - 0x55C];
};

typedef char check_Decoy[sizeof(Decoy) == 0x560 ? 1 : -1];

// The methods that take only types known here (matching/config/us/classes.tsv); a slot's function takes
// its class's object. The others (the notification handler, update, world-frame and event handler) are
// declared in functions/power_up.h.
void StartDecoy(Decoy* self);                       // class 0x4C's start method
void StepDecoy(Decoy* self, f32 t);                 // class 0x4C's step method
void CollectDecoyContacts(Decoy* self);             // class 0x4C's collect-contacts method

#endif
