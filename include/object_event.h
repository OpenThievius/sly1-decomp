// SPDX-License-Identifier: CC0-1.0
// What happens to an object when an attack or something else reaches it: its sender builds the event and
// hands it to DeliverObjectEvent, which finds the object that takes it (handleEvent).
#ifndef OBJECT_EVENT_H
#define OBJECT_EVENT_H

#include "common.h"
#include "placed_object.h"
#include "functions/memory_set.h"

// What an attack does to an object, which has these bits for each kind of attack
// (PlacedObject::eventFlagsByAttack).
enum ObjectEventFlag {
    OBJECT_EVENT_FLAG_STOP = 0x1,       // ends the attack: a roll stops
    OBJECT_EVENT_FLAG_RECOIL = 0x2,     // the cane bounces off
    OBJECT_EVENT_FLAG_ABSORB = 0x4,     // the object does not react
    OBJECT_EVENT_FLAG_KNOCK = 0x8,      // pushes the object
    OBJECT_EVENT_FLAG_STRIKE = 0x10,    // collects or breaks it
    OBJECT_EVENT_FLAG_DAMAGE = 0x20,    // costs a guard or a boss a hit; cleared once it is taken
};

struct ObjectEvent {
    PlacedObject* source;   // the object it comes from
    BaseObject* target;     // the part or the aim spot it hit
    f32 strength;           // the impulse of the push
    s32 eventFlags;         // ObjectEventFlag bits
    s32 attackMask;         // the AttackKind
    f32 sortKey;            // the order in which one attack's events are sent
    Vec4 pos;               // where it hit
    Vec4 velocity;          // how fast the attack moved there

    void Clear()
    {
        FillMemory(this, 0, (s32)sizeof(*this));
    }
};

#endif
