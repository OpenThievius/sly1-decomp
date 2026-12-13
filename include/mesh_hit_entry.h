// SPDX-License-Identifier: CC0-1.0
// The 0x30-byte hit CollectMeshHits (collider_contact.cpp) gives: the contact point, the normal,
// the depth, a kind (6 a face, 5 an edge, 4 a vertex) and the mesh feature hit. The camera's
// push-out, the player's probe, the explosive's blast and the pickups read it. Written for this
// project from what the game's code does.
#ifndef MESH_HIT_ENTRY_H
#define MESH_HIT_ENTRY_H

#include "common.h"
#include "placed_object.h"
#include "mesh_feature.h"

struct MeshHitEntry {
    Vec4 point;             // 0x00
    Vec4 normal;            // 0x10
    f32 depth;              // 0x20: how deep the hit is (ComputeCameraHitClearance ramps from it)
    s32 kind;               // 0x24
    MeshFeature feature;    // 0x28: the face, edge or vertex hit, by kind (CollectMeshHits); AddMeshContacts
                            //       makes it the contact's featureEnd1
    u8 pad2C[4];
};

// What ComputeConstrainedPushOut asks of each hit it gathers: a weight from the caller's context,
// the center, the point pushed and the hit (ComputeCameraHitClearance, GetSpanCandidateValue).
typedef f32 (*MeshHitWeigh)(void* ctx, void* center, void* point, MeshHitEntry* hit);

#endif
