// SPDX-License-Identifier: CC0-1.0
// The kinds of hit an object hands another through its apply-hit method (ApplyHitToPlayer for the
// player, ApplyHitToAgent for a guard, ...): the first word of a HitRequest (InitHitRequest).
// Written for this project from what the game's code does; the player's answer to each is in
// player_hurt.cpp. The senders named below are among those of the C. The level's scripts and
// data set the kind of a guard's attack part (AddScriptAgentAttackPart), a contact hazard or
// hazard zone (HazardReturnPoints::hitKind), a latched hit zone (LandMine::hitKind)
// and a blast (Explosive::hitKind), which is how kinds 4 and 6, which no C sends, reach the
// player.
#ifndef HIT_KIND_H
#define HIT_KIND_H

enum HitKind {
    // A guard's attack part, a thrown or shot projectile (UpdateThrownDart), a bomb rooster,
    // a blast, a hitting part touched (part mode 1 or 4, UpdatePlayer: a contact hazard), the
    // robo-falcon outside A Temporary Truce, the hover blaster and the turret van throwing Sly
    // off: knocked back, then a charm or death
    HIT_KIND_KNOCKBACK = 0,
    // A floor sensor in alarm mode (DetectFloorSensorTouch), and in the levels Carmelita's
    // shock-pistol shots (classes 0x3C, 0x3D, in every level that places her): held in place in
    // PLAYER_SUBSTATE_HURT_SHOCKED, a ring of the Electric Roll's texture around him (shocked)
    HIT_KIND_SHOCK = 1,
    // A tripped laser or a searchlight's zap in alarm mode, the robo-falcon in A Temporary
    // Truce, and in the levels the fire slugs' contact hazards: held in place in
    // PLAYER_SUBSTATE_HURT_BURNED, a ring of fire around him (burned)
    HIT_KIND_BURN = 2,
    // Feet in a liquid volume that drowns (UpdatePlayerWaterContact): Water Safety or a charm
    // saves him, else he drowns
    HIT_KIND_WATER = 3,
    // Pushed down at 1000 (g_sinkVelocity): only a charm saves him [inference: sinking]
    HIT_KIND_SINK = 4,
    // Falling wholly into a hazard zone of this kind (UpdateHazardZone: the bottomless pit), or
    // off Clockwerk's jetpack: Defy Gravity or a charm saves him, else he falls to his death
    HIT_KIND_PIT = 5,
    // A guard's attack part: knocked back, then down on the ground (PLAYER_SUBSTATE_KNOCKED_DOWN)
    HIT_KIND_KNOCKDOWN = 6,
};

#endif
