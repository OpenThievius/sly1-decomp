// SPDX-License-Identifier: CC0-1.0
// What an event carries to class 0x03's slot HandleObjectEvent (c03.h) and its overrides (the
// guards', the bosses', clue bottles', hit targets'...): its source, a radius, its flags, the kind
// of attack, a point and a direction, built by the senders. Written for this project from what retail's code
// does (build/swarm/st3/groups.tsv, g1452).
#ifndef OBJECT_EVENT_H
#define OBJECT_EVENT_H

#include "common.h"
#include "placed_object.h"

// ObjectEvent::eventFlags: what an event does to the object it reaches. Its senders are not in
// the C; the names follow what the receivers do with each bit.
enum ObjectEventFlag {
    OBJECT_EVENT_FLAG_4 = 0x4,              // set, a trigger zone ignores the event (HandleTriggerZoneEvent)
    OBJECT_EVENT_FLAG_KNOCK = 0x8,          // pushes the object (HandleObjectEvent applies an impulse at pos along direction)
    OBJECT_EVENT_FLAG_STRIKE = 0x10,        // collects a clue bottle, steps a hit target, breaks a group of children
    OBJECT_EVENT_FLAG_DAMAGE = 0x20,        // costs a guard or a boss a hit; the receiver clears it once taken
};

struct ObjectEvent {
    PlacedObject* source;   // 0x00: the object it came from; HandleFlaggedObjectEvent compares it with the active switched collider
    s32 id;                 // 0x04: compared with the receiver's id word (HandleClockwerkBossObjectEvent)
    f32 radius;             // 0x08: HandleObjectEvent
    s32 eventFlags;         // 0x0C: ObjectEventFlag bits
    s32 attackMask;         // 0x10: what kind of attack it is: guards pick their hit clip by it, the bosses their hit animation (bits 2 and 4), and 0x10 spares the pad's rumble (HandleFlaggedObjectEvent) and marks a hit on the flying Clockwerk
    u8 pad14[0x20 - 0x14];
    Vec4 pos;              // 0x20: where it happened: classes 0x42 and 0x43 play their hit sound there; a guard's height is its z
    Vec4 direction;        // 0x30: the direction it pushes in (OBJECT_EVENT_FLAG_KNOCK); passed on, raised, in the kind-6 message
};

#endif
