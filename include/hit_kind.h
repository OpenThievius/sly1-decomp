// SPDX-License-Identifier: CC0-1.0
// The kinds of hit an object hands another through its slot 76 (ApplyHitToPlayer for the player,
// ApplyHitToAgent for a guard, ...): the first word of a HitRequest (InitHitRequest). Written for
// this project from what retail's code does; the player's answer to each is in
// player_request.cpp. Kinds 4 and 6 have no sender in the C: they come from the level's data.
#ifndef HIT_KIND_H
#define HIT_KIND_H

enum HitKind {
    HIT_KIND_KNOCKBACK = 0,     // a guard's attack, a projectile, a blast: knocked back, then a charm or death
    HIT_KIND_SHOCK = 1,         // held in place in PLAYER_SUBSTATE_HURT_SHOCKED [inference: from its ring's texture, the Electric Roll's]
    HIT_KIND_BURN = 2,          // lasers, searchlights, fire slugs: held in place in PLAYER_SUBSTATE_HURT_BURNED [inference: burned]
    HIT_KIND_WATER = 3,         // falling in water: Water Safety or a charm saves him, else he drowns
    HIT_KIND_SINK = 4,          // dropped through the surface: only a charm saves him [inference: no sender in the C]
    HIT_KIND_PIT = 5,           // falling into a pit: Defy Gravity or a charm saves him, else he falls to his death
    HIT_KIND_KNOCKDOWN = 6,     // knocked back, then down on the ground (PLAYER_SUBSTATE_KNOCKED_DOWN) [inference: no sender in the C]
};

#endif
