// SPDX-License-Identifier: CC0-1.0
// The event an object sends to another through class 0x02's slot 45 (PlacedObjectDescriptor::handleEvent):
// HasObjectEventFlags, class 0x03's HandleObjectEvent (collider.h) and their overrides (the guards',
// the bosses', clue bottles', treasure chests'...). Its senders (the player's attacks, guards, shots,
// blasts, held and blinking objects) build it on their stacks, 0x40 bytes cleared, and hand it to
// DeliverObjectEvent, which picks the object it reaches and its flags. Written for this project
// from what retail's code does (matching/build/swarm/st3/groups.tsv, g1452, g2011).
#ifndef OBJECT_EVENT_H
#define OBJECT_EVENT_H

#include "common.h"
#include "placed_object.h"
#include "attack_kind.h"

extern "C" void* FillMemory(void* dst, s32 value, s32 size);

// ObjectEvent::eventFlags: what an event does to the object it reaches. DeliverObjectEvent takes
// them from the object's byte for the attack kind (PlacedObject::eventFlagsByAttack); the names
// follow what the receivers and the player do with each bit.
enum ObjectEventFlag {
    OBJECT_EVENT_FLAG_STOP = 0x1,           // the attack stops: the player's hitbox leaves, a roll ends (ApplyPlayerAttackHits)
    OBJECT_EVENT_FLAG_RECOIL = 0x2,         // the cane bounces off (PLAYER_CANE_MODE_RECOIL_A/B)
    OBJECT_EVENT_FLAG_ABSORB = 0x4,         // the object takes the event without reacting: a masked collider neither moves nor counts it, a struck switch is not turned on
    OBJECT_EVENT_FLAG_KNOCK = 0x8,          // pushes the object (HandleObjectEvent applies an impulse at pos from velocity)
    OBJECT_EVENT_FLAG_STRIKE = 0x10,        // collects a clue bottle or a pickup, steps a treasure chest, breaks a group of children
    OBJECT_EVENT_FLAG_DAMAGE = 0x20,        // costs a guard or a boss a hit; the receiver clears it once taken
};

struct ObjectEvent {
    PlacedObject* source;   // 0x00: the object it came from; HandleSignalRepeaterEvent compares it with the active switched collider
    BaseObject* target;     // 0x04: the object it hit (an aim spot, a touched part); DeliverObjectEvent starts its walk there, or at its parent when its class lacks flag 1
    f32 strength;           // 0x08: the sender's mass times a constant (ApplyPlayerAttackHits); HandleObjectEvent's impulse
    s32 eventFlags;         // 0x0C: ObjectEventFlag bits
    s32 attackMask;         // 0x10: the AttackKind: guards pick their hit clip by it, the bosses their hit animation
    f32 sortKey;            // 0x14: the order ApplyPlayerAttackHits sends its events in (CompareKeysAscending)
    u8 pad18[0x20 - 0x18];
    Vec4 pos;              // 0x20: where it happened: classes 0x42 and 0x43 play their hit sound there; a guard's height is its z
    Vec4 velocity;         // 0x30: the sender's velocity there (ComputeObjectMotionInFrame); it pushes along it (OBJECT_EVENT_FLAG_KNOCK); passed on in the kind-6 message

    // Zeroes the whole event. Through `this`, the frame address goes straight into the call's
    // argument register, so GCSE does not take it for an expression shared with the address
    // DeliverObjectEvent is given later (SendDiveLandingEvents).
    void Clear() { FillMemory(this, 0, (s32)sizeof(*this)); }
};

#endif
