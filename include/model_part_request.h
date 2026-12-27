// SPDX-License-Identifier: CC0-1.0
// The deferred request that draws a model part.
#ifndef MODEL_PART_REQUEST_H
#define MODEL_PART_REQUEST_H

#include "common.h"
#include "shapes.h"
#include "faded_transform.h"
#include "material.h"
#include "model_part.h"
#include "placed_object.h"
#include "vu0.h"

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

// Sets the depth a part's request is sorted at: the part's own, or its squared distance from the camera. toPart is its center
// from the camera's position.
inline void SetModelPartDepth(ModelPartRequest* request, const ModelPart* part, u128 toPart)
{
    if (part->sortDepth != MODEL_PART_SORT_BY_DISTANCE) {
        request->depth = part->sortDepth;
    } else {
        request->depth = Vu0::ToFloat(Vu0::Dot(toPart, toPart));
    }
}

// Calls the followObject method of a part's material animator, if it has both. object is the one the part belongs to.
inline void CallFollowObject(MaterialAnimator* animator, PlacedObject* object, ModelPartRequest* request)
{
    if (animator && animator->methods->followObject) {
        animator->methods->followObject(animator, object, request);
    }
}

#endif
