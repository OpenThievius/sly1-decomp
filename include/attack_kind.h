// SPDX-License-Identifier: CC0-1.0
// The kinds of attack the player's moves, guards and shots make. Written for this project from
// what the game's code does.
#ifndef ATTACK_KIND_H
#define ATTACK_KIND_H

// ObjectEvent::attackMask: the kind of attack an event comes from, which the player's moves,
// guards and shots send (DeliverObjectEvent), and which an aim spot answers to (AimSpot::attackMask).
enum AttackKind {
    ATTACK_KIND_HOOK = 0x1,         // only in an aim spot's mask: the hooks the cane reaches for
    ATTACK_KIND_CANE = 0x2,         // the cane's attacks, and a guard's blow
    ATTACK_KIND_JUMP_ATTACK = 0x4,  // the jump attack, and Dive Collection in the air
    ATTACK_KIND_DIVE = 0x8,         // the Dive power-up and Electric Roll
    ATTACK_KIND_PROJECTILE = 0x10,  // shots and blasts (the jetpack's rockets on Clockwerk); no pad rumble
    ATTACK_KIND_DIVE_LANDING = 0x20, // Dive Collection's landing
};

// The index of an object's byte of ObjectEventFlag bits for each kind of attack
// (PlacedObject::eventFlagsByAttack): DeliverObjectEvent reads the byte of the event's AttackKind,
// and CollidePlayerWithObject the byte of the player's attached hitbox (cane, Dive or Roll, jump
// attack), whose index FindFirstAttachedAttackVolume gives.
enum AttackEventSlot {
    ATTACK_EVENT_SLOT_CANE = 0,             // ATTACK_KIND_CANE
    ATTACK_EVENT_SLOT_DIVE = 1,             // ATTACK_KIND_DIVE
    ATTACK_EVENT_SLOT_JUMP_ATTACK = 2,      // ATTACK_KIND_JUMP_ATTACK
    ATTACK_EVENT_SLOT_PROJECTILE = 3,       // ATTACK_KIND_PROJECTILE
    ATTACK_EVENT_SLOT_DIVE_LANDING = 4,     // ATTACK_KIND_DIVE_LANDING
    ATTACK_EVENT_SLOT_COUNT = 5,
};

#endif
