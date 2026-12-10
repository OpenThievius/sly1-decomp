// SPDX-License-Identifier: CC0-1.0
// Class 0x35 (descriptor g_drawForwardingColliderClass, 0x550 bytes): a plain 0x03 object that adds no field of its
// own; its only own method is its draw, slot 37 (ForwardColliderDraw), which forwards to the
// collider's (DrawCollider). Named for that, the only thing the code shows of it. Written for this
// project from what retail's code does (matching/config/us/classes.tsv).
#ifndef DRAW_FORWARDING_COLLIDER_H
#define DRAW_FORWARDING_COLLIDER_H

#include "collider.h"

struct DrawForwardingCollider : Collider {
};

typedef char check_DrawForwardingCollider[sizeof(DrawForwardingCollider) == 0x550 ? 1 : -1];

#endif
