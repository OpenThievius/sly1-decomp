// SPDX-License-Identifier: CC0-1.0
// The 0x80-byte requests QueueDeferredRequest (group_marker.cpp) queues in the table at g_deferredRequests (.bss),
// 16-aligned; UpdateColorFade fills one. Written for this project from what retail's code does
// (build/swarm/st3/groups.tsv, g1785).
#ifndef DEFERRED_REQUEST_H
#define DEFERRED_REQUEST_H

#include "shapes.h"

// The five quadwords of transform BuildPlacedObjectTransform writes for a
// drawn object; DrawPlacedObjectParts copies them into the part drawer's request.
struct DrawTransform {
    Quad16 q[5];            // 0x00
};

struct __attribute__((aligned(16))) DeferredRequest {
    union {
        void* callback;          // 0x00: UpdateColorFade
        u32 w0;             // 0x00: QueueDeferredRequest (copies it as words)
    };
    f32 depth;              // 0x04: the object's distance along the camera's view direction, set by
                            // each queuer; its group's requests are drawn farthest first
                            // (CompareEntriesByValueDescending)
    s32 group;             // 0x08
    u8 pad0C[0x10 - 0x0C];
    DrawTransform block;    // 0x10: the transform QueuePlacedObjectDraw builds for DrawPlacedObjectParts
    union {
        Rgba4 col;          // 0x60: UpdateColorFade
        void* arg;          // 0x60: the object QueuePlacedObjectDraw queues DrawPlacedObjectParts for
    };
    u8 pad64[0x80 - 0x64];
};

typedef char check_DeferredRequest[sizeof(DeferredRequest) == 0x80 ? 1 : -1];

extern DeferredRequest g_deferredRequests[];    // .bss

#endif
