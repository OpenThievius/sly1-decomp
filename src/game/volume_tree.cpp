// SPDX-License-Identifier: CC0-1.0
// The face tree of a volume (FaceTreeNode, collider.h): reading it from the level data, and whether a point
// is inside the volume.
#include "common.h"
#include "collider.h"
#include "buffered_stream.h"
#include "vu0.h"
#include "functions/heap.h"
#include "functions/volume_tree.h"
#include "functions/buffered_stream.h"

// Links one of a node's two children, 0 for the back and 1 for the front, by its index in the table, -1 for none.
static inline void SetChild(FaceTreeNode* node, s32 child, FaceTreeNode* nodes, s32 index)
{
    if (index == -1) {
        node->children[child] = NULL;
    } else {
        node->children[child] = &nodes[index];
    }
}

// Reads the face tree of a volume: its planes, then the nodes that split space by them.
void ReadVolumeTree(BufferedStream* stream, s32* planeCountOut, FaceTreePlane** planesOut, s32* nodeCountOut,
                    FaceTreeNode** nodesOut)
{
    s32 planeCount = ReadStreamU16(stream);
    FaceTreePlane* planes = (FaceTreePlane*)AllocateFrontMemory(planeCount * sizeof(FaceTreePlane));
    for (s32 i = 0; i < planeCount; i++) {
        planes[i].dist = ReadStreamFloat(stream);
        ReadStreamVector3(stream, &planes[i].normal);
    }
    s32 nodeCount = ReadStreamU16(stream);
    FaceTreeNode* nodes = (FaceTreeNode*)AllocateFrontMemory(nodeCount * sizeof(FaceTreeNode));
    for (s32 i = 0; i < nodeCount; i++) {
        FaceTreeNode* node = &nodes[i];
        node->plane = &planes[ReadStreamU16(stream)];
        SetChild(node, 0, nodes, ReadStreamS16(stream));
        SetChild(node, 1, nodes, ReadStreamS16(stream));
    }
    *planeCountOut = planeCount;
    *planesOut = planes;
    *nodeCountOut = nodeCount;
    *nodesOut = nodes;
}

// Whether a point is inside a volume: whether its walk down the tree ends behind a plane. Nothing is
// inside an empty tree.
s32 IsPointInsideFaceTree(FaceTreeNode* self, Vec4* point)
{
    while (self) {
        FaceTreePlane* plane = self->plane;
        if (Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(plane->normal), Vu0::Q(*point))) - plane->dist < 0.0f) {
            self = self->back;
            if (!self) {
                return 1;
            }
        } else {
            self = self->front;
            if (!self) {
                return 0;
            }
        }
    }
    return 0;
}
