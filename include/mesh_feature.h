// SPDX-License-Identifier: CC0-1.0
// The feature of a collision mesh a contact or a hit touches: a vertex (an element of
// CollisionMesh::verts), an edge or a face. Which one it is follows from the contact's or hit's
// kind (ContactKind, collider.h): CollectMeshHits stores a face for kind 6, an edge for 5 and a
// vertex for 4, and the readers pick the arm by the kind (AddContactVertexBlendVelocity,
// ComputeLedgeOffsetForContact). Written for this project from what the game's code does.
#ifndef MESH_FEATURE_H
#define MESH_FEATURE_H

#include "common.h"

struct Vec4;
struct MeshEdge;        // mesh_collision.h
struct MeshFace;        // mesh_collision.h

union MeshFeature {
    Vec4* vertex;
    MeshEdge* edge;
    MeshFace* face;
    void* any;          // the feature whatever its kind: CreatePooledContact takes it so from its builders
};

#endif
