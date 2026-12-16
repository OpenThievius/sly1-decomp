// SPDX-License-Identifier: CC0-1.0
// ContactlessCollider (descriptor g_contactlessColliderClass, 0x570 bytes), a collider that takes
// no contacts: its only own method, its init method (InitContactlessCollider), sets bit 43 of
// Collider's colliderFlags, the flag SetColliderContactsDropped sets, which span collection, part
// contacts and notifier targeting skip; HazardZone and the player's body parts set it the same way.
// It adds nothing of its own that the code reads.
#ifndef CONTACTLESS_COLLIDER_H
#define CONTACTLESS_COLLIDER_H

#include "collider.h"

struct ContactlessCollider : Collider {
    Vec4 unusedVector;      // level properties 0x435, 0x436 and 0x437, loaded only: no code
    f32 unusedPair[2];      // reads them
    f32 unusedFloat;
    u8 reserved[4];         // no reader
};

typedef char check_ContactlessCollider[sizeof(ContactlessCollider) == 0x570 ? 1 : -1];

#endif
