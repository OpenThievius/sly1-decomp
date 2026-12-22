// SPDX-License-Identifier: CC0-1.0
// The level's visibility areas: loading them, and finding the areas a point or a sphere is in.
#include "common.h"
#include "base_object.h"
#include "placed_object.h"
#include "world.h"
#include "visibility_area_tree.h"
#include "plane_node.h"
#include "functions/base_object.h"
#include "functions/heap.h"
#include "functions/pose_source.h"
#include "functions/buffered_stream.h"
#include "functions/visibility_area_tree.h"
#include "vu0.h"

// A child in the tree of planes that is a leaf holds a mask of areas instead of a node's address.
enum VisibilityLeafBits {
    VISIBILITY_LEAF = 0x80000000,
    VISIBILITY_LEAF_AREAS = 0x7FFFFFFF,
    VISIBILITY_ALL_AREAS = 0x0FFFFFFF,  // what a level without areas gives
};

// Sets the object up as its world's tree.
void InitVisibilityAreaTree(VisibilityAreaTree* self)
{
    InitObject(self);
    self->world->visibilityAreaTree = self;
}

// Reads the tree of planes, the table of the areas each area sees, and the properties.
void LoadVisibilityAreaTree(VisibilityAreaTree* self, BufferedStream* stream)
{
    ReadPlaneTree(stream, &self->nodeCount, &self->root);
    self->areaCount = ReadStreamU16(stream);
    self->visibleAreas = (s32*)AllocateFrontMemory(self->areaCount * sizeof(s32));
    for (s32 i = 0; i < self->areaCount; i++) {
        self->visibleAreas[i] = ReadStreamU32(stream);
    }
    ReadPropertyRecords(self, stream);
}

// The areas of a leaf, and with them the areas that every one of them sees.
s32 ExpandMaskThroughTable(VisibilityAreaTree* self, s32 bits)
{
    bits &= VISIBILITY_LEAF_AREAS;
    if (bits == 0) {
        return 0;
    }
    s32 seen = -1;
    for (s32 i = 0; i < self->areaCount; i++) {
        if (bits & (1 << i)) {
            seen &= self->visibleAreas[i];
        }
    }
    return seen | bits;
}

// Adds to *out the areas, widened by what they see, of each leaf below node that a sphere reaches.
void QueryVisibilityTreeMask(VisibilityAreaTree* self, sptr node, u128 point, f32 radius, s32* out)
{
    if (node < 0) {
        *out = ExpandMaskThroughTable(self, node);
    } else {
        // Go down the side of each plane the sphere is on; when it is on both, take the leaves above the
        // plane first and go on below.
        f32 near = -radius;
        sptr next;
        do {
            PlaneNode* plane = (PlaneNode*)node;
            f32 distance = Vu0::ToFloat(Vu0::Dot(Vu0::Q(point), Vu0::Q(plane->normal))) - plane->offset;
            if (distance < near) {
                next = plane->below;
            } else if (radius < distance) {
                next = plane->above;
            } else {
                next = plane->above;
                if ((u32)next & VISIBILITY_LEAF) {
                    *out |= ExpandMaskThroughTable(self, next);
                } else {
                    QueryVisibilityTreeMask(self, next, point, radius, out);
                }
                next = plane->below;
            }
            node = next;
        } while (!((u32)next & VISIBILITY_LEAF));
        *out |= ExpandMaskThroughTable(self, next);
    }
}

// The areas a sphere reaches and what they see; every area when the level has no tree.
void QueryVisibilityAreaMask(VisibilityAreaTree* self, f32 radius, Vec4* point, s32* out)
{
    if (self && self->root) {
        u128 quad = Vu0::Q(*point);
        *out = 0;
        QueryVisibilityTreeMask(self, (sptr)self->root, quad, radius, out);
    } else {
        *out = VISIBILITY_ALL_AREAS;
    }
}

// The areas a point is in, without what they see; every area when the level has no tree.
void LookupVisibilityTreeLeaf(VisibilityAreaTree* self, Vec4* point, s32* out)
{
    s32 mask;
    sptr node;
    PlaneNode* plane;
    if (!self || !(plane = (PlaneNode*)(node = (sptr)self->root))) {
        mask = VISIBILITY_ALL_AREAS;
    } else if ((u32)node & VISIBILITY_LEAF) {
        mask = node & VISIBILITY_LEAF_AREAS;
    } else {
        u128 p = Vu0::Q(*point);
        for (;;) {
            if (Vu0::ToFloat(Vu0::Dot(p, Vu0::Q(plane->normal))) - plane->offset < 0.0f) {
                node = plane->below;
                if ((u32)node & VISIBILITY_LEAF) {
                    mask = node & VISIBILITY_LEAF_AREAS;
                    break;
                }
                plane = (PlaneNode*)node;
            } else {
                sptr child = plane->above;
                if ((u32)child & VISIBILITY_LEAF) {
                    mask = child & VISIBILITY_LEAF_AREAS;
                    break;
                }
                plane = (PlaneNode*)child;
            }
        }
    }
    *out = mask;
}
