// SPDX-License-Identifier: CC0-1.0
// ContactlessCollider: a collider that nothing touches (SetColliderContactsDropped at set-up). Two to
// Tango, Straight to the Top, The King of the Hill and Duel by the Dragon each have one, below the
// level.
#ifndef CONTACTLESS_COLLIDER_H
#define CONTACTLESS_COLLIDER_H

#include "collider.h"

struct ContactlessCollider : Collider {
    Vec4 unusedVector;      // level properties that nothing reads
    f32 unusedPair[2];
    f32 unusedFloat;        // 1000 to 3000 in the levels
};

typedef char check_ContactlessCollider[sizeof(ContactlessCollider) == 0x570 ? 1 : -1];

#endif
