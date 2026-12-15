// SPDX-License-Identifier: CC0-1.0
// The visibility area tree (class 0x86): the level's plane tree of visibility areas and its table
// of area masks, read from the stream, and the queries that give the mask of the areas a point or
// a sphere is in. Its name is ours, after the class.
#include "common.h"
#include "base_object.h"
#include "placed_object.h"
#include "shapes.h"
#include "world.h"
#include "visibility_area_tree.h"
#include "plane_node.h"
#include "functions/base_object.h"
#include "functions/heap.h"
#include "functions/pose_source.h"
#include "functions/buffered_stream.h"
#include "functions/visibility_area_tree.h"
#include "vu0.h"

// The visibility area tree's init method: base init and registers itself as its world's tree.
void InitVisibilityAreaTree(VisibilityAreaTree* self)
{
    InitObject(self);
    self->world->visibilityAreaTree = self;
}

// The visibility area tree's load method: reads the plane tree, a 16-bit count and that many 32-bit
// masks of the area table, then the property records.
void LoadVisibilityAreaTree(VisibilityAreaTree* self, BufferedStream* stream)
{
    ReadPlaneTree(stream, &self->itemCount, &self->root);
    s32 n = ReadBufferedU16(stream);
    self->valueCount = n;
    self->values = (s32*)AllocateFrontMemory(n * sizeof(s32));
    for (s32 i = 0; i < self->valueCount; i++) {
        self->values[i] = ReadBufferedU32(stream);
    }
    ReadPropertyRecords(self, stream);
}

// Turns a leaf mask into the full mask: ANDs the area table's masks of every set bit together and
// ORs the result with the mask (0 for an empty mask).
s32 ExpandMaskThroughTable(VisibilityAreaTree* self, s32 bits)
{
    s32 acc;
    bits &= 0x7FFFFFFF;
    if (bits == 0) return 0;
    acc = -1;
    for (s32 i = 0; i < self->valueCount; i++) {
        if ((bits >> i) & 1) acc &= self->values[i];
    }
    return acc | bits;
}

// The mask of the leaves within radius of point under node: the walk follows the near side,
// descends into the far side too where the sphere straddles the plane, and ORs each leaf's mask
// (ExpandMaskThroughTable) into *out.
void QueryVisibilityTreeMask(VisibilityAreaTree* self, sptr node, u128 point, f32 radius, s32* out)
{
    // A leaf: its mask is the answer.
    if (node < 0) {
        *out = ExpandMaskThroughTable(self, node);
    } else {
        // Follow the side of each plane the sphere is on; where it straddles a plane, the far
        // side's leaves are taken too, down to the near side's leaf.
        f32 near = -radius;
        sptr next;
        do {
            PlaneNode* n = (PlaneNode*)node;
            f32 d = Vu0::ToFloat(Vu0::Dot(Vu0::Q(point), Vu0::Q(n->normal))) - n->offset;
            if (d < near) {
                next = n->below;
            } else if (radius < d) {
                next = n->above;
            } else {
                next = n->above;
                if ((u32)next & 0x80000000) {
                    *out |= ExpandMaskThroughTable(self, next);
                } else {
                    QueryVisibilityTreeMask(self, next, point, radius, out);
                }
                next = n->below;
            }
            node = next;
        } while (!((u32)next & 0x80000000));
        *out |= ExpandMaskThroughTable(self, next);
    }
}

// Writes the mask of the areas a sphere (point and radius) reaches into *out, from the world's
// tree; 0x0FFFFFFF (every area) when there is no tree object or no plane tree.
void QueryVisibilityAreaMask(VisibilityAreaTree* self, f32 radius, u128* vec, s32* out)
{
    if (self != NULL && self->root != NULL) {
        u128 point = *vec;
        *out = 0;
        QueryVisibilityTreeMask(self, (sptr)self->root, point, radius, out);
    } else {
        *out = 0x0FFFFFFF;
    }
}

// Finds the tree's leaf that holds a point and stores its mask in *out, without widening it
// through the table; 0x0FFFFFFF (every area) when there is no tree object or no plane tree.
void LookupVisibilityTreeLeaf(VisibilityAreaTree* self, Vec4* point, s32* out)
{
    s32 mask;
    sptr node;
    PlaneNode* n;
    if (self == NULL || (n = (PlaneNode*)(node = (sptr)self->root)) == NULL) {
        mask = 0x0FFFFFFF;
    } else if ((u32)node & 0x80000000) {
        mask = node & 0x7FFFFFFF;
    } else {
        u128 p = Vu0::Q(*point);
        for (;;) {
            if (Vu0::ToFloatMoved(Vu0::Dot(p, Vu0::Q(n->normal))) - n->offset < 0.0f) {
                node = n->below;
                if ((u32)node & 0x80000000) {
                    mask = node & 0x7FFFFFFF;
                    break;
                }
                n = (PlaneNode*)node;
            } else {
                sptr child = n->above;
                if ((u32)child & 0x80000000) {
                    mask = child & 0x7FFFFFFF;
                    break;
                }
                n = (PlaneNode*)child;
            }
        }
    }
    *out = mask;
}
