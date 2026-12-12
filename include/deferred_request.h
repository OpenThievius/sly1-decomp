// SPDX-License-Identifier: CC0-1.0
// The 0x80-byte requests QueueDeferredRequest (group_marker.cpp) queues in the table at g_deferredRequests (.bss),
// 16-aligned; UpdateColorFade fills one. Written for this project from what retail's code does.
#ifndef DEFERRED_REQUEST_H
#define DEFERRED_REQUEST_H

#include "shapes.h"
#include "scaled_transform.h"

struct __attribute__((aligned(16))) DeferredRequest {
    void (*callback)(DeferredRequest* request); // 0x00: the request's draw function, called with the request (SubmitDeferredRequests):
                            // DrawPlacedObjectParts, DrawScreenFill (UpdateColorFade), DrawTrailRibbon, the bosses' and
                            // Sly's ring draws; DrawModelPart takes it through its own type (ModelPartRequest)
    f32 depth;              // 0x04: the object's distance along the camera's view direction, set by
                            // each queuer; its group's requests are drawn farthest first
                            // (CompareEntriesByValueDescending)
    s32 group;              // 0x08
    u8 pad0C[0x10 - 0x0C];
    ScaledTransform block;  // 0x10: the transform QueuePlacedObjectDraw builds for DrawPlacedObjectParts;
                            // a particle system's request keeps only its fade in block.outerFade
                            // (QueueParticleSystemDraw, WriteParticlePacket)
    union {
        Rgba4 col;          // 0x60: UpdateColorFade
        void* arg;          // 0x60: the object the callback draws, of the kind it takes: a TextureRenderObject (DrawPlacedObjectParts), a boss or the player (the ring draws), a trail (DrawTrailRibbon), a particle system (WriteParticlePacket)
    };
    u8 pad64[0x80 - 0x64];
};

typedef char check_DeferredRequest[sizeof(DeferredRequest) == 0x80 ? 1 : -1];

extern DeferredRequest g_deferredRequests[];    // .bss

#endif
