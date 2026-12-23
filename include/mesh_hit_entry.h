// SPDX-License-Identifier: CC0-1.0
// A place where a sphere touches a collision mesh (CollectSphereMeshHits, collider_contact.cpp).
#ifndef MESH_HIT_ENTRY_H
#define MESH_HIT_ENTRY_H

#include "common.h"
#include "placed_object.h"
#include "mesh_feature.h"

struct MeshHitEntry {
    Vec4 point;
    Vec4 normal;
    f32 depth;              // the sphere's surface to the mesh along the normal, negative where the mesh reaches in
    s32 kind;               // a ContactKind (collider.h): with a face, an edge or a vertex
    MeshFeature feature;    // that face, edge or vertex
};

// What ComputeConstrainedPushOut asks of a hit: how much room value has along the hit's normal. Where that is
// negative, value is pushed until it is 0. context, center and value are the function's own arguments.
typedef f32 (*MeshHitClearanceFn)(void* context, void* center, void* value, MeshHitEntry* hit);

#endif
