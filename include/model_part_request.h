// SPDX-License-Identifier: CC0-1.0
// The deferred request that draws a model part.
#ifndef MODEL_PART_REQUEST_H
#define MODEL_PART_REQUEST_H

#include "common.h"
#include "shapes.h"
#include "scaled_transform.h"
#include "placed_object.h"

struct PlacedObjectModel;      // placed_model_parts.h
struct ModelPart;           // model_part.h
struct ModelPartState;      // model_part.h

// The start of a DeferredRequest (deferred_request.h), then what DrawModelPart draws.
struct __attribute__((aligned(16))) ModelPartRequest {
    void (*fn)(ModelPartRequest* self);
    f32 dist;               // the sort depth: the part's own, or its squared distance from the camera
    s32 kind;               // the draw group (ModelPart::kind)
    ScaledTransform block;  // the part's transform; its outer fade is the strips' alpha, the inner the outlines'
    Vec4 pos;               // the part's center in the world
    PlacedObject* obj;
    PlacedObjectModel* model;
    ModelPart* part;
    ModelPartState* state;  // null for none
};

typedef char check_ModelPartRequest[sizeof(ModelPartRequest) == 0x80 ? 1 : -1];

#endif
