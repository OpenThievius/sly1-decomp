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
            s16 x;          // 0x00
            s16 y;          // 0x02
        };
        s16 v[2];           // 0x00
    };
    s16 face[2];            // 0x04: its own face, then the face across it (CreateMeshPairContacts)
    MeshEdge* next;         // 0x08: the next edge of a face's list (CollectMeshEdgeHitsFromFaces)
    MeshEdge* link;         // 0x0C: the next edge of the list of the face across it (ReadMeshFromStream)
};

// A face of a collision mesh (CollisionMesh::faces, 0x20 bytes): its plane, then flags (8 marks a face
// CreateMeshPairContacts has tried). ReadMeshFromStream builds it, CopyMeshTransformed and
// AdvanceColliderMeshMotion recompute its plane.
struct MeshFace {
    Vec4 normal;            // 0x00
    f32 dist;               // 0x10: the plane's distance from the origin, the normal's dot product
                            // with the vertex ref (stored as its bits)
    MeshEdge* edges;        // 0x14: the edges that bound it, linked by next (CollectMeshEdgeHitsFromFaces)
    MeshEdge* acrossEdges;  // 0x18: the edges whose face across is this one, linked by link (ReadMeshFromStream)
    u16 flags;              // 0x1C: 1 the face may be hit, 2 its edges are collected (CollectMeshEdgeHitsFromFaces)
    u16 ref;                // 0x1E: the vertex the plane passes through (the first of the three
                            // ReadMeshFromStream reads)
};

// A 0x70-byte hit CollectTreeNodeSpans fills (CollectEdgeContacts, AddSweptPartMeshContact) and GroupEdgesByKey
// sorts: four quads, two floats, two words, the edge it came from and a link.
struct MeshHit {
    Vec4 firstPoint;        // 0x00
    Vec4 secondPoint;       // 0x10
    Vec4 firstAxis;         // 0x20
    Vec4 secondAxis;        // 0x30
    f32 entryTime;          // 0x40
    f32 exitTime;           // 0x44
    u8 pad48[0x50 - 0x48];
    union {
        s32 entryWord;            // 0x50
        MeshFace* entryFace;      // 0x50: the face crossed at the entry (CollectTreeNodeSpans; AddSweptPartMeshContact pushes along its plane); CreateMeshPairContacts's faces either side of the hit
    };
    union {
        s32 exitWord;            // 0x54
        MeshFace* exitFace;
    };
    MeshEdge* edge;         // 0x58
    s32 keyEnd;             // 0x5C: which end of the edge is the key (0 or 1)
    MeshHit* next;          // 0x60
};

#endif
