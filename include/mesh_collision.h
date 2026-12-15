// SPDX-License-Identifier: CC0-1.0
// A collision mesh's edge, face and the hit its edges give (CollisionMesh::edges, CollisionMesh::faces), as
// the colliders, the ledge test and the range records read them.
#ifndef MESH_COLLISION_H
#define MESH_COLLISION_H

#include "common.h"
#include "placed_object.h"

// An edge of a collision mesh (CollisionMesh::edges): its two vertex indices first. ReadMeshFromStream
// builds them: each one in its face's list (next) and in the list of the face across it (link).
struct MeshEdge {
    union {
        struct {
            s16 x;
            s16 y;
        };
        s16 v[2];
    };
    s16 face[2];            // its own face, then the face across it (CreateMeshPairContacts)
    MeshEdge* next;         // the next edge of a face's list (CollectMeshEdgeHitsFromFaces)
    MeshEdge* link;         // the next edge of the list of the face across it (ReadMeshFromStream)
};

// A face of a collision mesh (CollisionMesh::faces, 0x20 bytes): its plane, then flags (8 marks a face
// CreateMeshPairContacts has tried). ReadMeshFromStream builds it, CopyMeshTransformed and
// AdvanceColliderMeshMotion recompute its plane.
struct MeshFace {
    Vec4 normal;
    f32 dist;               // the plane's distance from the origin, the normal's dot product
                            // with the vertex ref (stored as its bits)
    MeshEdge* edges;        // the edges that bound it, linked by next (CollectMeshEdgeHitsFromFaces)
    MeshEdge* acrossEdges;  // the edges whose face across is this one, linked by link (ReadMeshFromStream)
    u16 flags;              // 1 the face may be hit, 2 its edges are collected (CollectMeshEdgeHitsFromFaces)
    u16 ref;                // the vertex the plane passes through (the first of the three
                            // ReadMeshFromStream reads)
};

// A 0x70-byte hit CollectTreeNodeSpans fills (CollectEdgeContacts, AddSweptPartMeshContact) and GroupEdgesByKey
// sorts: four quads, two times, the faces crossed at entry and exit, the edge it came from and a link.
struct MeshHit {
    Vec4 firstPoint;
    Vec4 secondPoint;
    Vec4 firstAxis;
    Vec4 secondAxis;
    f32 entryTime;
    f32 exitTime;
    u8 reserved[8];
    MeshFace* entryFace;    // the face crossed at the entry (CollectTreeNodeSpans; AddSweptPartMeshContact pushes along its plane); CreateMeshPairContacts's faces either side of the hit
    MeshFace* exitFace;     // the face crossed at the exit
    MeshEdge* edge;
    s32 keyEnd;             // which end of the edge is the key (0 or 1)
    MeshHit* next;
};

#endif
