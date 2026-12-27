// SPDX-License-Identifier: CC0-1.0
// The kinds of attack the player's moves, guards and shots make.
#ifndef ATTACK_KIND_H
#define ATTACK_KIND_H

// The bit of ObjectEvent::attackMask an attack sends, and of AimSpot::attackMask what a spot answers to.
enum AttackKind {
    ATTACK_KIND_HOOK = 0x1,         // not an attack: a hook, which the cane reaches for
    ATTACK_KIND_CANE = 0x2,         // the cane's attacks, and a guard's blow
    ATTACK_KIND_JUMP_ATTACK = 0x4,  // the jump attack, and Dive Collection in the air
    ATTACK_KIND_DIVE = 0x8,         // the Dive power-up and Electric Roll
    ATTACK_KIND_PROJECTILE = 0x10,  // shots and blasts; no pad rumble
    ATTACK_KIND_DIVE_LANDING = 0x20, // Dive Collection's landing
};

// An attack kind's index in PlacedObject::eventFlagsByAttack.
enum AttackEventSlot {
    ATTACK_EVENT_SLOT_CANE = 0,
    ATTACK_EVENT_SLOT_DIVE = 1,
    ATTACK_EVENT_SLOT_JUMP_ATTACK = 2,
    ATTACK_EVENT_SLOT_PROJECTILE = 3,
    ATTACK_EVENT_SLOT_DIVE_LANDING = 4,
    ATTACK_EVENT_SLOT_COUNT = 5,
};

#endif
