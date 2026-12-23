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
    f32 depth;              // how deep the mesh reaches into the sphere there
    s32 kind;               // a ContactKind (collider.h): with a face, an edge or a vertex
    MeshFeature feature;    // that face, edge or vertex
};

// What ComputeConstrainedPushOut asks of a hit: how far to push along its normal. context, center and point are
// the function's own arguments.
typedef f32 (*MeshHitClearanceFn)(void* context, void* center, void* point, MeshHitEntry* hit);

#endif
