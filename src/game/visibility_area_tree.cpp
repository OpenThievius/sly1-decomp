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
#include "functions/object_loading.h"
#include "functions/buffered_stream.h"
#include "functions/visibility_area_tree.h"
#include "vu0.h"

// A child in the tree of planes that is a leaf holds a mask of areas instead of a node's address.
enum VisibilityLeafBits {
    VISIBILITY_LEAF = 0x80000000,
    VISIBILITY_LEAF_AREAS = 0x7FFFFFFF,
};

// Whether a child in the tree of planes is a leaf.
static inline s32 IsVisibilityLeaf(sptr node)
{
    return (u32)node & VISIBILITY_LEAF;
}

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

// Returns the areas of a leaf along with the areas that every one of them sees.
s32 AddSeenVisibilityAreas(VisibilityAreaTree* self, s32 areas)
{
    areas &= VISIBILITY_LEAF_AREAS;
    if (areas == 0) {
        return 0;
    }
    s32 seen = -1;
    for (s32 i = 0; i < self->areaCount; i++) {
        if (areas & (1 << i)) {
            seen &= self->visibleAreas[i];
        }
    }
    return seen | areas;
}

// Adds to *out the areas, widened by what they see, of each leaf below node that a sphere reaches. When node is
// itself a leaf, sets *out to its areas, widened the same way.
void CollectVisibilityAreasBelowNode(VisibilityAreaTree* self, sptr node, u128 center, f32 radius, s32* out)
{
    if (IsVisibilityLeaf(node)) {
        *out = AddSeenVisibilityAreas(self, node);
        return;
    }
    // Go down the side of each plane the sphere is on; when it is on both, take the leaves above the plane first and
    // go on below.
    do {
        PlaneNode* plane = (PlaneNode*)node;
        sptr next;
        f32 distance = Vu0::ToFloat(Vu0::Dot(center, Vu0::Q(plane->normal))) - plane->offset;
        if (distance < -radius) {
            next = plane->below;
        } else if (radius < distance) {
            next = plane->above;
        } else {
            sptr above = plane->above;
            if (IsVisibilityLeaf(above)) {
                *out |= AddSeenVisibilityAreas(self, above);
            } else {
                CollectVisibilityAreasBelowNode(self, above, center, radius, out);
            }
            next = plane->below;
        }
        node = next;
    } while (!IsVisibilityLeaf(node));
    *out |= AddSeenVisibilityAreas(self, node);
}

// Sets *out to the areas a sphere reaches and what they see, or to every area when the level has no tree.
void FindVisibilityAreasOfSphere(VisibilityAreaTree* self, f32 radius, Vec4* center, s32* out)
{
    if (self && self->root) {
        u128 quad = Vu0::Q(*center);
        *out = 0;
        CollectVisibilityAreasBelowNode(self, (sptr)self->root, quad, radius, out);
    } else {
        *out = VISIBILITY_ALL_AREAS;
    }
}

// Sets *out to the areas a point is in, without what they see, or to every area when the level has no tree.
void FindVisibilityAreasAtPoint(VisibilityAreaTree* self, Vec4* point, s32* out)
{
    s32 mask;
    PlaneNode* plane;
    sptr node;
    if (self) {
        plane = self->root;
        node = (sptr)plane;
    }
    if (!self || !plane) {
        mask = VISIBILITY_ALL_AREAS;
    } else if (IsVisibilityLeaf(node)) {
        mask = node & VISIBILITY_LEAF_AREAS;
    } else {
        u128 p = Vu0::Q(*point);
        for (;;) {
            if (Vu0::ToFloat(Vu0::Dot(p, Vu0::Q(plane->normal))) - plane->offset < 0.0f) {
                node = plane->below;
                if (IsVisibilityLeaf(node)) {
                    mask = node & VISIBILITY_LEAF_AREAS;
                    break;
                }
                plane = (PlaneNode*)node;
            } else {
                sptr child = plane->above;
                if (IsVisibilityLeaf(child)) {
                    mask = child & VISIBILITY_LEAF_AREAS;
                    break;
                }
                plane = (PlaneNode*)child;
            }
        }
    }
    *out = mask;
}
