// SPDX-License-Identifier: CC0-1.0
// CLASS_DRAW_FORWARDING_OBJECT (descriptor g_drawForwardingObjectClass, 0x2D0 bytes), a placed
// object that adds no fields of its own to PlacedObject; its only own method is its draw method
// (ForwardPlacedObjectDraw), which forwards to the placed object's (DrawPlacedObject). Named for
// that, the only thing the code shows of it.
#ifndef DRAW_FORWARDING_OBJECT_H
#define DRAW_FORWARDING_OBJECT_H

#include "placed_object.h"
struct Camera;          // camera.h

struct DrawForwardingObject : PlacedObject {
};

typedef char check_DrawForwardingObject[sizeof(DrawForwardingObject) == 0x2D0 ? 1 : -1];

#endif
