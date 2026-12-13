// SPDX-License-Identifier: CC0-1.0
// Class 0x52 (descriptor g_drawForwardingObjectClass, 0x2D0 bytes), a placed object that adds no fields of its
// own to class 0x02; its only own method is its draw method (ForwardPlacedObjectDraw), which
// forwards to the placed object's (DrawPlacedObject). Named for that, the only thing the code
// shows of it. Written for this project from what retail's code does (matching/config/us/classes.tsv).
#ifndef DRAW_FORWARDING_OBJECT_H
#define DRAW_FORWARDING_OBJECT_H

#include "placed_object.h"

struct DrawForwardingObject : PlacedObject {
};

typedef char check_DrawForwardingObject[sizeof(DrawForwardingObject) == 0x2D0 ? 1 : -1];

// The methods (matching/config/us/classes.tsv). The draw method only calls the shared
// DrawPlacedObject with its arguments.
void ForwardPlacedObjectDraw(DrawForwardingObject* self, void* camera, void* quads);   // class 0x52's draw method

#endif
