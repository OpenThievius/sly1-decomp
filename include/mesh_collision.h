// SPDX-License-Identifier: CC0-1.0
// The edges and faces of a collision mesh (CollisionMesh, placed_object.h).
#ifndef MESH_COLLISION_H
#define MESH_COLLISION_H

#include "common.h"
#include "placed_object.h"

// An edge, once for the two faces that share it.
struct MeshEdge {
    s16 v[2];               // the vertices at its ends
    s16 face[2];            // its own face and the one across it
    MeshEdge* next;         // the next edge of its own face
    MeshEdge* link;         // the next edge the face across it does not own
};

// MeshFace::flags: the marks a mesh query sets on the faces it visits and clears before it returns.
#define MESH_FACE_NEAR 0x1               // edge spans: its bounding sphere reaches the collider
#define MESH_FACE_EDGES_DONE 0x2         // edge spans: its edges are collected
#define MESH_FACE_VISITED 0x4            // face path search: reached
#define MESH_FACE_SEEN 0x8               // mesh pair contacts: already scored for this vertex group
#define MESH_FACE_REACHED 0x10           // sphere hits: the sphere reaches its plane within its bounds
#define MESH_FACE_EDGES_TESTED 0x20      // sphere hits: its edges are tested
#define MESH_FACE_FACE_TESTED 0x40       // sphere hits: tested for a face hit
#define MESH_FACE_FACE_HIT 0x80          // sphere hits: the sphere touches its inside
#define MESH_FACE_SWEEP_REACHED 0x100    // swept segment: among the faces the query reached
#define MESH_FACE_SWEEP_EDGES_TESTED 0x200 // swept segment: its edges' capsules are tested

// A face: a convex polygon and its plane.
struct MeshFace {
    Vec4 normal;
    f32 dist;               // of the plane from the origin, along the normal
    MeshEdge* edges;        // its own edges (MeshEdge::next)
    MeshEdge* acrossEdges;  // the edges it shares that other faces own (MeshEdge::link)
    u16 flags;              // MESH_FACE_*
    u16 ref;                // a vertex the plane passes through
};

#endif
