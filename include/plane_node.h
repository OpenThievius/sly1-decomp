// SPDX-License-Identifier: CC0-1.0
// One plane of a plane tree (the point graph's triangle tree, PointGraph::faces; the visibility
// area tree, VisibilityAreaTree::root): a normal and an offset, and the two children, below and
// above the plane. A child is a node's address, a leaf (a GraphTri's address with bit 0 set,
// LoadPointGraph; a mask with bit 31 set, ReadPlaneTree) or, in the point graph, 0 for none. It is
// kept as an integer for its tag.
#ifndef PLANE_NODE_H
#define PLANE_NODE_H

#include "common.h"
#include "placed_object.h"

struct PlaneNode {
    Vec4 normal;            // 0x00
    f32 offset;             // 0x10
    sptr below;             // 0x14: the child on the plane's near side
    sptr above;             // 0x18
};

#endif
