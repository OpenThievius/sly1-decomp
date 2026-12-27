// SPDX-License-Identifier: CC0-1.0
// CLASS_DRAW_FORWARDING_OBJECT (descriptor g_drawForwardingObjectClass): a placed object with a draw method of
// its own that only draws it as a placed object.
#ifndef DRAW_FORWARDING_OBJECT_H
#define DRAW_FORWARDING_OBJECT_H

#include "placed_object.h"

struct DrawForwardingObject : PlacedObject {
};

typedef char check_DrawForwardingObject[sizeof(DrawForwardingObject) == 0x2D0 ? 1 : -1];

#endif
