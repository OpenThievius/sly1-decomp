// SPDX-License-Identifier: CC0-1.0
// The kinds of hit one object gives another (HitRequest::kind, hit_request.h). Each hurts Sly in its
// own way (player_hurt.cpp), and some of his moves save him from one kind.
#ifndef HIT_KIND_H
#define HIT_KIND_H

enum HitKind {
    HIT_KIND_KNOCKBACK = 0,     // a blow, a shot or a blast: he is thrown back
    HIT_KIND_SHOCK = 1,         // an electric floor, Carmelita's shots: he is held in place, shocked
    HIT_KIND_BURN = 2,          // a laser, a searchlight, fire: he is held in place, burning
    HIT_KIND_WATER = 3,         // water up to his chest: he drowns unless he has Water Safety
    HIT_KIND_SINK = 4,          // he is pushed straight down
    HIT_KIND_PIT = 5,           // a bottomless fall: he falls to his death unless he has Defy Gravity
    HIT_KIND_KNOCKDOWN = 6,     // a heavy blow: he is thrown back and lies on the ground
};

#endif
