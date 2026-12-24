// SPDX-License-Identifier: CC0-1.0
// TargetHit: something the player may jump at, an object or a point on the ground, and where the
// jump lands (player_leap.cpp). ChooseBestTargetCandidate picks the best of a list of them. The places he has
// stood (Player::safePlaces) are kept as targets too, so that he can be tossed back to one.
#ifndef TARGET_HIT_H
#define TARGET_HIT_H

#include "common.h"
#include "placed_object.h"

struct TargetHit {
    union {
        Vec4 objectQuad;            // the object and its distance as one quadword; unused
        struct {
            BaseObject* obj;        // the object aimed at, none for a point on the ground
            f32 curveDistance;      // the distance along its curve or round a sneak point, for an object that has one
            f32 time;               // of a place he has stood, the clock then; unused
        };
    };
    Vec4 point;                     // where the jump lands
};

typedef char check_TargetHit[sizeof(TargetHit) == 0x20 ? 1 : -1];

#endif
