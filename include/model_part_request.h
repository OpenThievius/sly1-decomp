// SPDX-License-Identifier: CC0-1.0
// The deferred request that draws a model part.
#ifndef MODEL_PART_REQUEST_H
#define MODEL_PART_REQUEST_H

#include "common.h"
#include "shapes.h"
#include "faded_transform.h"
#include "placed_object.h"

struct ModelPart;           // model_part.h
struct ModelPartState;      // model_part.h

// The start of a DeferredRequest (deferred_request.h), then what DrawModelPart draws.
struct __attribute__((aligned(16))) ModelPartRequest {
    void (*callback)(ModelPartRequest* self);
    f32 depth;              // ModelPart::sortDepth, or its squared distance from the camera
    s32 group;              // ModelPart::drawGroup, or that of fading parts
    FadedTransform transform; // the part's
    Vec4 pos;               // the part's center in the world
    PlacedObject* obj;
    PlacedObjectModel* model;
    ModelPart* part;
    ModelPartState* state;  // null for none
};

typedef char check_ModelPartRequest[sizeof(ModelPartRequest) == 0x80 ? 1 : -1];

#endif
