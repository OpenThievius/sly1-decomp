// SPDX-License-Identifier: CC0-1.0
// PointGraphObject, a walkable area of a level: points joined by links, the triangles between them, and
// a plane tree that finds the triangle under a place. Agents (Agent::pathGraph) path over it, and the
// swamp's piranhas and the chickens stay on it.
#ifndef POINT_GRAPH_OBJECT_H
#define POINT_GRAPH_OBJECT_H

#include "base_object.h"
#include "placed_object.h"
#include "plane_node.h"

struct GraphPoint;

// A link between two points; length is their distance on the ground plane, the cost of crossing it.
struct GraphLink {
    GraphPoint* ends[2];
    f32 length;
};

// A point and the links that meet there. links has room for one more, which a search adds to reach a
// goal inside a triangle.
struct GraphPoint {
    Vec4 pos;
    s32 linkCount;
    GraphLink** links;
};

#define GRAPH_TRI_CORNER_COUNT 3

struct GraphTri {
    GraphPoint* corner[GRAPH_TRI_CORNER_COUNT];
};

struct PointGraph {
    s32 pointCount;
    GraphPoint* points;
    s32 linkCount;
    s32 outerLinkCount;     // the first links, the area's outline: a place off the graph is snapped to them
    GraphLink* links;
    s32 triCount;
    GraphTri* tris;
    s32 planeCount;
    PlaneNode* planes;      // the plane tree over the triangles, its root first
};

struct PointGraphObject : BaseObject {
    PointGraph graph;
};

typedef char check_PointGraphObject[sizeof(PointGraphObject) == 0x58 ? 1 : -1];
typedef char check_PointGraph[sizeof(PointGraph) == 0x24 ? 1 : -1];
typedef char check_GraphLink[sizeof(GraphLink) == 12 ? 1 : -1];

#endif
