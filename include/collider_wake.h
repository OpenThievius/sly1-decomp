// SPDX-License-Identifier: CC0-1.0
// Waking a collider's tree after something it touched has changed.
#ifndef COLLIDER_WAKE_H
#define COLLIDER_WAKE_H

#include "common.h"
#include "collider.h"
#include "functions/placed_object.h"

// Ends the rest of a collider's tree, unless the tree is locked and does not move at all.
inline void WakeUnlockedTree(Collider* collider)
{
    if (!(collider->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) {
        ResetRootRestFrames(collider);
    }
}

#endif
