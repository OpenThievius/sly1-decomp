// SPDX-License-Identifier: CC0-1.0
// The queries of the face tree of a collision mesh (FaceTreeNode, a BSP tree of its faces): the parts of a
// segment inside the solid, a sphere's side and a point's leaf; and the copy of a tree.
#include "common.h"
#include "collider.h"
#include "vu0.h"
#include "mesh_collision.h"
#include "functions/heap.h"
#include "functions/face_tree.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"

// The stand-in nodes ClassifySphereInFaceTree puts behind a cut face when that side is wholly outside the solid, and in
// front of one when that side is wholly in it: their faces have no normal, so that every point lies far in front of the
// first and far behind the second.
MeshFace g_faceTreeOutsideFace = { { 0.0f, 0.0f, 0.0f, 0.0f }, -100000000.0f };
MeshFace g_faceTreeInsideFace = { { 0.0f, 0.0f, 0.0f, 0.0f }, 100000000.0f };
FaceTreeNode g_faceTreeOutsideNode = { &g_faceTreeOutsideFace, NULL, NULL };
FaceTreeNode g_faceTreeInsideNode = { &g_faceTreeInsideFace, NULL, NULL };

// An entry of the tree walk's stack: the part of the segment from start on, in a subtree.
struct TreeWalkEntry {
    FaceTreeNode* node;     // the subtree still to walk (null: the segment is in a leaf)
    f32 start;              // where the part starts
    FaceTreeNode* solid;    // the node behind whose face the part lies (null: in front)
    MeshFace* face;         // the face crossed at start
};

// How many parts of the segment can wait on the walk's stack.
#define TREE_WALK_CAPACITY 32

// Intersects a segment with a face tree: writes to spans (at most max) each run of the segment
// that lies inside the solid, with the points, the fractions of the segment and the faces where it
// enters and leaves. With groups (one per node) a run is also split where the solid node's group
// changes. Returns the number of runs.
s32 CollectFaceTreeSpans(FaceTreeNode* root, Vec4* segStart, Vec4* segEnd, s32* groups, s32 max, ColliderSpan* spans)
{
    TreeWalkEntry cur;
    TreeWalkEntry stack[TREE_WALK_CAPACITY];
    TreeWalkEntry* top = stack;
    ColliderSpan* span = NULL;
    ColliderSpan* freeSpan = spans;
    // The whole segment from the root, and below it on the stack its end (0 to 1, in front).
    cur.node = root;
    cur.start = 0.0f;
    cur.solid = NULL;
    cur.face = NULL;
    top->node = NULL;
    top->start = 1.0f;
    top->solid = NULL;
    top->face = NULL;
    for (;;) {
        // A leaf: a solid part either extends the open span (same exit face, same group) or
        // starts a new one; then take the next part from the stack.
        while (!cur.node) {
            if (cur.solid) {
                if (span && cur.face == span->exitFace &&
                    (!groups || span->group == groups[cur.solid - root])) {
                    Vu0::Q(span->point[1]) = Vu0::PointBetween(*segStart, *segEnd, top->start);
                    span->exitFace = top->face;
                    span->normal[1] = top->face ? top->face->normal : g_zeroVector;
                    span->time[1] = top->start;
                } else {
                    if (freeSpan - spans >= max) {
                        return max;
                    }
                    span = freeSpan++;
                    FillMemory(span, 0, sizeof(ColliderSpan));
                    Vu0::Q(span->point[0]) = Vu0::PointBetween(*segStart, *segEnd, cur.start);
                    Vu0::Q(span->point[1]) = Vu0::PointBetween(*segStart, *segEnd, top->start);
                    span->entryFace = cur.face;
                    span->exitFace = top->face;
                    if (cur.face) {
                        span->normal[0] = cur.face->normal;
                    }
                    if (top->face) {
                        span->normal[1] = top->face->normal;
                    }
                    span->time[0] = cur.start;
                    span->time[1] = top->start;
                    if (groups) {
                        span->group = groups[cur.solid - root];
                    }
                }
            }
            if (top <= stack) {
                return freeSpan - spans;
            }
            cur = *top;
            top--;
        }
        // A node: both ends on one side follow that side; a crossing within the part splits it,
        // the far piece pushed for later.
        MeshFace* face = cur.node->face;
        f32 startDistance = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Vec::Of(*segStart), Vu0::Vec::Of(face->normal))) - face->dist;
        f32 endDistance = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(*segEnd), Vu0::Vec::Of(face->normal))) - face->dist;
        if (startDistance <= 0.0f && endDistance <= 0.0f) {
            cur.solid = cur.node;
            cur.node = cur.node->back;
            continue;
        }
        if (startDistance > 0.0f && endDistance > 0.0f) {
            cur.solid = NULL;
            cur.node = cur.node->front;
            continue;
        }
        // Where the segment crosses the plane, and the distances at the part's two ends.
        f32 crossAt = startDistance / (startDistance - endDistance);
        f32 partStartDistance = endDistance * cur.start + (1.0f - cur.start) * startDistance;
        f32 partEndDistance = endDistance * top->start + (1.0f - top->start) * startDistance;
        if (cur.start < crossAt && crossAt < top->start) {
            top++; // Bug: nothing checks that the stack has room.
            top->start = crossAt;
            top->face = cur.node->face;
            if (partStartDistance <= 0.0f) {
                top->solid = NULL;
                top->node = cur.node->front;
            } else {
                top->solid = cur.node;
                top->node = cur.node->back;
            }
        }
        if (partStartDistance < 0.0f || (partStartDistance == 0.0f && partEndDistance <= 0.0f)) {
            cur.solid = cur.node;
            cur.node = cur.node->back;
        } else {
            cur.solid = NULL;
            cur.node = cur.node->front;
        }
    }
}

// Writes the next node of a cut tree, for a face the sphere cuts. A side the sphere cuts too gets the node written for
// it (below or above, not used otherwise). For a side wholly inside or outside: behind the face null means inside, in
// front of it null means outside, and the other case gets its stand-in node.
static inline void WriteCutNode(FaceTreeNode** output, MeshFace* face, s32 belowSide, FaceTreeNode* below, s32 aboveSide,
                                FaceTreeNode* above)
{
    (*output)->face = face;
    switch (belowSide) {
    case FACE_TREE_INSIDE:
        (*output)->back = NULL;
        break;
    case FACE_TREE_OUTSIDE:
        (*output)->back = &g_faceTreeOutsideNode;
        break;
    case FACE_TREE_CUT:
        (*output)->back = below;
        break;
    }
    switch (aboveSide) {
    case FACE_TREE_INSIDE:
        (*output)->front = &g_faceTreeInsideNode;
        break;
    case FACE_TREE_OUTSIDE:
        (*output)->front = NULL;
        break;
    case FACE_TREE_CUT:
        (*output)->front = above;
        break;
    }
    (*output)++;
}

// Returns the side of a face tree a sphere is on (FaceTreeSide). A node the sphere cuts, unless both its sides
// are outside or both inside, is copied to *output with its children replaced by the cut parts of the two sides,
// so that the nodes written form the part of the tree the sphere touches and the last one is its root.
s32 ClassifySphereInFaceTree(FaceTreeNode* node, Vec4* center, f32 radius, FaceTreeNode** output)
{
    f32 distance;
    s32 answer;
    while (node) {
        distance = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(*center), Vu0::Q(node->face->normal))) - node->face->dist;
        if (radius < distance) {
            node = node->front;
            continue;
        }
        if (distance < -radius) {
            node = node->back;
            continue;
        }
        s32 belowAnswer;
        s32 aboveAnswer;
        FaceTreeNode* belowCut;
        FaceTreeNode* aboveCut;
        if (node->back) {
            belowAnswer = ClassifySphereInFaceTree(node->back, center, radius, output);
            belowCut = *output - 1;
        } else {
            belowAnswer = FACE_TREE_INSIDE;
        }
        if (node->front) {
            aboveAnswer = ClassifySphereInFaceTree(node->front, center, radius, output);
            aboveCut = *output - 1;
        } else {
            aboveAnswer = FACE_TREE_OUTSIDE;
        }
        if (belowAnswer == aboveAnswer && aboveAnswer != FACE_TREE_CUT) {
            answer = aboveAnswer;
        } else {
            WriteCutNode(output, node->face, belowAnswer, belowCut, aboveAnswer, aboveCut);
            answer = FACE_TREE_CUT;
        }
        goto done;
    }
    // A leaf: the side of the last plane it is on.
    answer = radius < distance ? FACE_TREE_OUTSIDE : FACE_TREE_INSIDE;
done:
    return answer;
}

// Returns the node behind whose face the part of the solid that holds a point lies, or null when the point is
// outside the solid.
FaceTreeNode* FindFaceTreeNodeForPoint(Vec4* pos, FaceTreeNode* node)
{
    u128 p = Vu0::Q(*pos);
    for (;;) {
        MeshFace* face = node->face;
        if (Vu0::ToFpuFloat(Vu0::Dot(p, Vu0::Q(face->normal))) - face->dist < 0.0001f) {
            if (!node->back) {
                return node;
            }
            node = node->back;
        } else {
            node = node->front;
            if (!node) {
                return NULL;
            }
        }
    }
}

// Returns a pointer into one block moved to the same place in a copy of the block.
template <class T> static inline T* RelocatePointer(T* pointer, void* oldBase, void* newBase)
{
    return (T*)((u8*)newBase + ((u8*)pointer - (u8*)oldBase));
}

// Copies the face tree of mesh for copy, a copy of the mesh: the new nodes, in front memory, point at
// the copy's faces.
void CloneFaceTree(CollisionMesh* mesh, MeshTree* src, CollisionMesh* copy, MeshTree* dst)
{
    dst->count = src->count;
    dst->cutNodeCapacity = src->cutNodeCapacity;
    dst->nodes = (FaceTreeNode*)AllocateFrontMemory(src->count * sizeof(FaceTreeNode));
    for (s32 i = 0; i < dst->count; i++) {
        FaceTreeNode* srcNode = &src->nodes[i];
        FaceTreeNode* dstNode = &dst->nodes[i];
        dstNode->face = RelocatePointer(srcNode->face, mesh->faces, copy->faces);
        dstNode->back = srcNode->back ? RelocatePointer(srcNode->back, src->nodes, dst->nodes) : NULL;
        dstNode->front = srcNode->front ? RelocatePointer(srcNode->front, src->nodes, dst->nodes) : NULL;
    }
}
