// SPDX-License-Identifier: CC0-1.0
// A node of a plane tree (the point graph's triangle tree, the visibility area tree): a plane and what
// lies on either side of it. A child is another node's address, 0 for none in the point graph, or a leaf:
// a GraphTri's address with bit 0 set there, an area mask with bit 31 set in the visibility tree. It is an
// integer for those tags.
#ifndef PLANE_NODE_H
#define PLANE_NODE_H

#include "common.h"
#include "placed_object.h"

struct PlaneNode {
    Vec4 normal;
    f32 offset;
    sptr below;             // the child under the plane, toward -normal
    sptr above;             // the child over it
};

#endif
