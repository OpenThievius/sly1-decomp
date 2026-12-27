// SPDX-License-Identifier: CC0-1.0
// A collider with a draw method of its own that only calls the collider's (ForwardColliderDraw).
#ifndef DRAW_FORWARDING_COLLIDER_H
#define DRAW_FORWARDING_COLLIDER_H

#include "collider.h"

struct DrawForwardingCollider : Collider {
};

typedef char check_DrawForwardingCollider[sizeof(DrawForwardingCollider) == 0x550 ? 1 : -1];

#endif
