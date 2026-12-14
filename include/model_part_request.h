// SPDX-License-Identifier: CC0-1.0
// The 0x80-byte deferred request queued for each model part drawn (QueuePlacedObjectModelParts, the
// model part collider's draws, the active set solver's), whose function DrawModelPart draws it.
// Written for this project from what the game's code does.
#ifndef MODEL_PART_REQUEST_H
#define MODEL_PART_REQUEST_H

#include "common.h"
#include "shapes.h"
#include "scaled_transform.h"
#include "placed_object.h"

struct AttachmentCopy;      // placed_model_parts.h
struct ModelPart;           // model_part.h
struct ModelPartState;      // model_part.h

struct __attribute__((aligned(16))) ModelPartRequest {
    void (*fn)(ModelPartRequest* self); // 0x00: DrawModelPart, which SubmitDeferredRequests calls as a DeferredRequest's callback
    f32 dist;               // 0x04: the sort depth: the part's own, or its squared distance from the camera
    s32 kind;               // 0x08: the draw group (ModelPart::kind)
    u8 pad0C[0x10 - 0x0C];
    union {
        ScaledTransform block; // 0x10: the object's transform and the part's two fades (the outer one the
                            // strips' alpha, the inner one, times the outer, the outlines'), as the queuers
                            // build it
        Mat4A m;            // 0x10: the transform, as DrawModelPart copies it into the part's header
    };
    union {
        Vec4 pos;           // 0x60: the part's center in the world, as the queuers place it
        Quad16 center;      // 0x60: the same, as DrawModelPart copies it into the part's header
    };
    PlacedObject* obj;      // 0x70: the object drawn; a collider with face references (Collider::faceStarts)
                            // keeps the range records per strip (MeshRangeCache)
    AttachmentCopy* model;  // 0x74: its model (PlacedObject::model)
    ModelPart* part;        // 0x78
    ModelPartState* state;  // 0x7C: the part's state, 0 for none
};

typedef char check_ModelPartRequest[sizeof(ModelPartRequest) == 0x80 ? 1 : -1];

#endif
