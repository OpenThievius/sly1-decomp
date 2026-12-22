// SPDX-License-Identifier: CC0-1.0
// The part of a collision mesh that a contact or hit touches; its kind (ContactKind) says which it is.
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
    void* any;          // whatever its kind
};

#endif
