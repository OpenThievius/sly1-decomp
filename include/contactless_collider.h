// SPDX-License-Identifier: CC0-1.0
// Class 0x49 (descriptor g_contactlessColliderClass, 0x570 bytes), a collider that takes no contacts: its only
// own method, its init method (InitContactlessCollider), sets bit 43 of Collider's colliderFlags, the flag
// SetColliderContactsDropped sets, which span collection, part contacts and notifier targeting
// skip; class 0x37 and the player's body parts set it the same way. It adds nothing of its own
// that the code reads. Written for this project from what the game's code does.
#ifndef CONTACTLESS_COLLIDER_H
#define CONTACTLESS_COLLIDER_H

#include "collider.h"

struct ContactlessCollider : Collider {
    u8 reserved[0x20];      // 0x550: no reader
};

typedef char check_ContactlessCollider[sizeof(ContactlessCollider) == 0x570 ? 1 : -1];

#endif
