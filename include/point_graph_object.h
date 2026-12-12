// SPDX-License-Identifier: CC0-1.0
// Class 0x8A (descriptor g_pointGraphObjectClass, 0x58 bytes), a direct child of 0x01: a graph of points,
// links and faces read from the level stream (LoadPointGraph). Written for this project from
// what retail's code does (matching/config/us/classes.tsv).
//
// Fields follow the parent's 0x34 bytes and end at the descriptor's size; they are named for
// what the code does with them; step 6 of the roadmap may rename them.
#ifndef POINT_GRAPH_OBJECT_H
#define POINT_GRAPH_OBJECT_H

#include "base_object.h"
#include "placed_object.h"
struct PointGraphObject;
struct Stream8A;

struct Stream8A;  // the level stream the graph is read from (ReadBufferedU16 and friends)

struct GraphPoint;

// A link (12 bytes, PointGraph::links): its two points and the ground-plane distance between
// them (MeasurePointGraphEdges), the cost SearchPointGraph adds for crossing it.
struct GraphLink { GraphPoint* a; GraphPoint* b; f32 length; };

// A point (32 bytes): its position (ReadBufferedVector3) and the links that meet there. LoadPointGraph
// leaves room for one link more than it reads: FindPointGraphPath links a search's goal there.
struct GraphPoint { Vec4 pos; s32 linkCount; GraphLink** links; u8 pad2[8]; };

// A face (32 bytes), a node of the plane tree over the graph's triangles (read as a PlaneNode): a
// plane (ReadBufferedVector3, then a float) and its two sides, each another face, a triangle
// (tagged with bit 0) or none.
struct GraphFace {
    u8 normal[0x10];        // 0x00: the plane's normal (PlaneNode::normal)
    f32 planeOffset;        // 0x10: the plane's offset along it (PlaneNode::offset)
    void* below;            // 0x14: the side at or below the plane (PlaneNode::below): a GraphFace, a GraphTri with bit 0 set, or 0 (LoadPointGraph)
    void* above;            // 0x18: the side above it (PlaneNode::above), the same kinds
    u8 pad2[8];
};

// A triangle (12 bytes, PointGraph::tris): its three corners (PickRandomPointOnPointGraph).
struct GraphTri { GraphPoint* corner[3]; };

// The graph: the points, the links (12-byte records, two kinds), and the faces.
struct PointGraph {
    s32 pointCount;         // 0x00
    GraphPoint* points;     // 0x04
    s32 linkCount;          // 0x08
    s32 outerLinkCount;     // 0x0C: the links read first, the only ones SnapPointToPointGraph measures [inference: the graph's outer edges]
    u8* links;              // 0x10
    s32 triCount;           // 0x14
    u8* tris;               // 0x18
    s32 faceCount;          // 0x1C
    GraphFace* faces;       // 0x20
};

// 0x8A: the graph, right after the root's fields.
struct PointGraphObject : BaseObject {
    PointGraph graph;       // 0x34
};

typedef char check_PointGraphObject[sizeof(PointGraphObject) == 0x58 ? 1 : -1];
typedef char check_PointGraph[sizeof(PointGraph) == 0x24 ? 1 : -1];
typedef char check_GraphLink[sizeof(GraphLink) == 12 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void LoadPointGraph(PointGraphObject* o, Stream8A* in);     // 0x8A slot 10

#endif
