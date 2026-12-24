// SPDX-License-Identifier: CC0-1.0
// Copies of a collision mesh (CollisionMesh, collider.h), and the edges that meet at one of its vertices.
#include "common.h"
#include "vu0.h"
#include "collider.h"
#include "mesh_collision.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/collision_mesh.h"
#include "functions/face_tree.h"

// Empties a collision mesh. Its radius and its faces' centers and radii are left as they are.
void ClearCollisionMesh(CollisionMesh* self)
{
    self->vertCount = 0;
    self->verts = NULL;
    self->faceCount = 0;
    self->faces = NULL;
    self->edgeCount = 0;
    self->edges = NULL;
}

// Copies a collision mesh into front memory, transformed by a matrix when one is given; the copy
// shares the edge list.
void CopyMeshTransformed(CollisionMesh* src, const Mat4A* matrix, CollisionMesh* dst)
{
    dst->vertCount = src->vertCount;
    dst->verts = (Vec4*)CopyToFrontMemory(src->vertCount * sizeof(Vec4), src->verts);
    dst->faceCount = src->faceCount;
    dst->faces = (MeshFace*)CopyToFrontMemory(src->faceCount * sizeof(MeshFace), src->faces);
    dst->faceCenters = (Vec4*)CopyToFrontMemory(src->faceCount * sizeof(Vec4), src->faceCenters);
    dst->faceRadii = (f32*)CopyToFrontMemory(src->faceCount * sizeof(f32), src->faceRadii);
    dst->edgeCount = src->edgeCount;
    dst->edges = src->edges;
    if (matrix) {
        // Points move with w 1, normals with w 0; a face's distance comes from its first vertex.
        for (s32 i = 0; i < dst->vertCount; i++) {
            Vec4* vertex = &dst->verts[i];
            TransformByMatrixWithW(matrix, vertex, 1.0f, vertex);
        }
        for (s32 i = 0; i < dst->faceCount; i++) {
            MeshFace* face = &dst->faces[i];
            TransformByMatrixWithW(matrix, &face->normal, 0.0f, &face->normal);
            Vu0::StoreX(face->dist, Vu0::Dot(Vu0::Q(face->normal), Vu0::Q(dst->verts[face->ref])));
            Vec4* point = &dst->faceCenters[i];
            TransformByMatrixWithW(matrix, point, 1.0f, point);
        }
    }
}

// Whether an edge is among the first count of a list.
static inline s32 IsEdgeListed(s32 count, MeshEdge** edges, const MeshEdge* edge)
{
    s32 i;
    for (i = 0; i < count; i++) {
        if (edge == edges[i]) {
            break;
        }
    }
    return i < count;
}

// Collects the edges of a mesh that end at a vertex, each once and at most maxOut, from the faces its
// tree finds near the vertex. Returns how many.
s32 CollectVertexEdges(CollisionMesh* mesh, MeshTree* tree, s32 vertex, s32 maxOut, MeshEdge** out)
{
    PushBackMemoryMark();
    FaceTreeNode* hits = (FaceTreeNode*)AllocateBackMemory(tree->cutNodeCapacity * sizeof(FaceTreeNode));
    FaceTreeNode* hitsEnd = hits;
    if (ClassifySphereInFaceTree(tree->nodes, &mesh->verts[vertex], 1.0f, &hitsEnd) != FACE_TREE_CUT) {
        PopBackMemoryMark();
        return 0;
    }
    s32 hitCount = hitsEnd - hits;
    s32 found = 0;
    for (s32 i = 0; i < hitCount; i++) {
        for (MeshEdge* edge = hits[i].face->edges; edge; edge = edge->next) {
            if ((vertex == edge->v[0] || vertex == edge->v[1]) && !IsEdgeListed(found, out, edge) && found < maxOut) {
                out[found++] = edge;
            }
        }
    }
    PopBackMemoryMark();
    return found;
}
