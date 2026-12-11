// SPDX-License-Identifier: CC0-1.0
// The file from 0x1907E0 to 0x191EC0 (its .rodata from 0x24B64C, its .data from 0x269B78): the
// point graph (class 0x8A), a plane tree over a walkable mesh's triangles with its point
// searches, paths, snapping and random points, and the screen owner. Both edges are choices: the
// cut after the seeking agent (seeking_agent.cpp) and the one before the target vectors
// (target_vector.cpp) are by role, and those files' heads give where each could lie. The screen
// owner's word cannot start the target vectors' unit (target_vector.cpp says why), so it and its
// two setters end this file. Its name is ours, after the point graph.
#include "common.h"
#include "hit_request.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "point_graph_object.h"
#include "world.h"
#include "step_sequence.h"
#include "screen_element.h"
#include "globals.h"
#include "pad_record.h"
#include "effect.h"
#include "vu0.h"
#include "object_message.h"
#include "plane_node.h"
#include "spr_transfer.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/collider_contact.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/point_graph.h"
#include "functions/math_helpers.h"
#include "math_constants.h"

extern "C" void* CopyBytes(void* dst, const void* src, s32 n);
extern "C" void SyncDataCache(s32 a);
void MeasurePointGraphEdges(PointGraph* graph);

f32 g_turnAngleSearchOrder[11] = { 0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.5f, -1.5f, 2.0f, -2.0f, 2.5f, -2.5f };
s32 g_screenOwner = 0;

// An untagged plane-tree child (low bit clear) is another node: gives it; a tagged child gives 0.
u32 GetNeighborFace(u32 child)
{
    return (child & 1) ? 0 : child;
}

// A tagged plane-tree child (low bit set) is a triangle: gives it with the tag cleared; an untagged
// child gives 0.
s32 GetNeighborTriangle(s32 child)
{
    if (child & 1) return child & ~1;
    return 0;
}

// A node of the binary tree over the point graph's triangles: a plane (normal and offset) and
// the two sides. A side with its low bit set is a triangle (GetNeighborTriangle), otherwise
// another node.

// Walks a plane tree from node with point p: on the side p lies (more than 1e-4 above the node's
// plane or not), a tagged child gives its triangle (GetNeighborTriangle) and an untagged one is
// descended into; 0 when the walk ends without a triangle.
s32 FindPointGraphTriangle(PlaneNode* node, Vec4* point)
{
    while (node != 0) {
        f32 height = Vu0::ToFloat(Vu0::Dot(Vu0::Q(*point), Vu0::Q(node->normal))) - node->offset;
        if (height > 1e-4f) {
            s32 triangle = GetNeighborTriangle(node->above);
            if (triangle != 0) {
                return triangle;
            }
            node = (PlaneNode*)node->above;
        } else {
            s32 triangle = GetNeighborTriangle(node->below);
            if (triangle != 0) {
                return triangle;
            }
            node = (PlaneNode*)node->below;
        }
    }
    return 0;
}

// Finds the graph triangle that contains point p by walking the plane tree from node: each plane
// sends the walk above or below (both when the point is within 1.0 of the plane) and a neighboring
// triangle is returned as soon as one is found; 0 when none.
s32 FindPointGraphTriangleWithin(PlaneNode* node, Vec4* point)
{
    while (node != 0) {
        f32 height = Vu0::ToFloat(Vu0::Dot(Vu0::Q(*point), Vu0::Q(node->normal))) - node->offset;
        if (!(height < -1.0f)) {
            s32 triangle;
            // Clearly above: only the above side.
            if (height > 1.0f) {
                triangle = GetNeighborTriangle(node->above);
                if (triangle != 0) {
                    return triangle;
                }
                node = (PlaneNode*)node->above;
                continue;
            }
            // Near the plane: search the above side whole first.
            triangle = GetNeighborTriangle(node->above);
            if (triangle != 0) {
                return triangle;
            }
            triangle = FindPointGraphTriangleWithin((PlaneNode*)node->above, point);
            if (triangle != 0) {
                return triangle;
            }
        }
        // Below or near the plane: go on down the below side.
        {
            s32 triangle = GetNeighborTriangle(node->below);
            if (triangle != 0) {
                return triangle;
            }
            node = (PlaneNode*)node->below;
        }
    }
    return 0;
}

// Where a point lies against a plane, by its height above it (ClassifyAgainstUnitRange): within 1
// counts as on the plane.
enum PlaneSide {
    PLANE_SIDE_ABOVE = 0,
    PLANE_SIDE_BELOW = 1,
    PLANE_SIDE_ON = 2,
};

// PLANE_SIDE_ABOVE for a height above 1, PLANE_SIDE_BELOW for below -1, PLANE_SIDE_ON within [-1, 1].
s32 ClassifyAgainstUnitRange(f32 height)
{
    if (height > 1.0f) return PLANE_SIDE_ABOVE;
    if (height < -1.0f) return PLANE_SIDE_BELOW;
    return PLANE_SIDE_ON;
}

// An entry of the tree walk of CollectSegmentSpansInPlaneTree: a node still to test (0 once a side ends), the
// node whose triangle the part reached (0 when it left the tree) and where along the segment the
// part starts. A part that reached a triangle becomes a span.
struct SegmentWalkEntry {
    PlaneNode* node;
    s32 leaf;
    f32 t;
};

// The point at t along the segment from a to b.
struct SegmentPoint {
    static u128 At(const Vec4& a, const Vec4& b, f32 t)
    {
        return Vu0::MulXSum(Vu0::Q(a), Vu0::Scalar(1.0f - t), Vu0::Q(b), Vu0::Scalar(t));
    }
};

// Walks a plane tree along the segment a to b and collects, up to max, the spans (entry and exit)
// of the segment inside the tree's solid leaves into spans; returns how many. A 32-entry stack
// holds the far sides still to visit.
s32 CollectSegmentSpansInPlaneTree(PlaneNode* root, Vec4* a, Vec4* b, s32 max, ColliderSpan* spans)
{
    SegmentWalkEntry cur;
    SegmentWalkEntry stack[32];
    SegmentWalkEntry* top;
    ColliderSpan* span;
    ColliderSpan* last;

    span = spans;
    last = 0;
    top = stack;
    cur.node = root;
    cur.leaf = 0;
    cur.t = 0.0f;
    top->node = 0;
    top->leaf = 0;
    top->t = 1.0f;
    for (;;) {
        // A side ended: a part that reached a triangle becomes a span (joined to the last one when
        // they touch); then take the next far side from the stack.
        while (cur.node == 0) {
            if (cur.leaf != 0) {
                if (last != 0 && cur.t == last->time[1]) {
                    Vu0::Q(last->q[1]) = SegmentPoint::At(*a, *b, top->t);
                    last->time[1] = top->t;
                } else {
                    if (span - spans >= max) {
                        return max;
                    }
                    last = span++;
                    last->spanKind = 3;     // a span inside the graph's area
                    Vu0::Q(last->q[0]) = SegmentPoint::At(*a, *b, cur.t);
                    Vu0::Q(last->q[1]) = SegmentPoint::At(*a, *b, top->t);
                    last->time[0] = cur.t;
                    last->time[1] = top->t;
                }
            }
            if (top <= stack) {
                return span - spans;
            }
            cur = *top;
            top--;
        }
        // Where both ends lie against this node's plane (within 1 counts as on it).
        f32 heightA = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(*a), Vu0::Q(cur.node->normal))) - cur.node->offset;
        f32 heightB = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(*b), Vu0::Q(cur.node->normal))) - cur.node->offset;
        s32 sideA = ClassifyAgainstUnitRange(heightA);
        s32 sideB = ClassifyAgainstUnitRange(heightB);
        // Wholly below (or touching): the below side.
        if ((sideA == PLANE_SIDE_BELOW && sideB != PLANE_SIDE_ABOVE) || (sideB == PLANE_SIDE_BELOW && sideA != PLANE_SIDE_ABOVE)) {
            cur.leaf = (s32)cur.node;
            cur.node = (PlaneNode*)GetNeighborFace(cur.node->below);
        } else if ((sideA == PLANE_SIDE_ABOVE && sideB != PLANE_SIDE_BELOW) || (sideB == PLANE_SIDE_ABOVE && sideA != PLANE_SIDE_BELOW)) {
            // Wholly above: the above side, a triangle or a node.
            if (GetNeighborTriangle(cur.node->above) != 0) {
                cur.leaf = (s32)cur.node;
                cur.node = 0;
            } else {
                cur.node = (PlaneNode*)cur.node->above;
                cur.leaf = 0;
            }
        } else if (sideA == PLANE_SIDE_ON && sideB == PLANE_SIDE_ON) {
            // Along the plane: the below side.
            cur.leaf = (s32)cur.node;
            cur.node = (PlaneNode*)GetNeighborFace(cur.node->below);
        } else {
            // Crossing it: split at the crossing, the far part onto the stack.
            f32 cut = heightA / (heightA - heightB);
            f32 heightAtPart = heightB * cur.t + (1.0f - cur.t) * heightA;
            f32 heightAtPartEnd = heightB * top->t + (1.0f - top->t) * heightA;
            if (cur.t < cut && cut < top->t) {
                top++;
                top->t = cut;
                if (heightAtPart <= 0.0f) {
                    if (GetNeighborTriangle(cur.node->above) != 0) {
                        top->leaf = (s32)cur.node;
                        top->node = 0;
                    } else {
                        top->node = (PlaneNode*)cur.node->above;
                        top->leaf = 0;
                    }
                } else {
                    top->leaf = (s32)cur.node;
                    top->node = (PlaneNode*)GetNeighborFace(cur.node->below);
                }
            }
            if (heightAtPart < 0.0f || (heightAtPart == 0.0f && heightAtPartEnd <= 0.0f)) {
                cur.leaf = (s32)cur.node;
                cur.node = (PlaneNode*)GetNeighborFace(cur.node->below);
            } else {
                if (GetNeighborTriangle(cur.node->above) != 0) {
                    cur.leaf = (s32)cur.node;
                    cur.node = 0;
                } else {
                    cur.node = (PlaneNode*)cur.node->above;
                    cur.leaf = 0;
                }
            }
        }
    }
}

// A straight path between the two points is free (0) only when it crosses the plane tree as one span running
// the whole segment (times 0 to 1); any other result blocks it (1).
s32 IsPointPathShortcutBlocked(void* tree, Vec4* from, Vec4* to)
{
    ColliderSpan spans[2];
    switch (CollectSegmentSpansInPlaneTree((PlaneNode*)tree, from, to, 2, spans)) {
    case 0:
        return 1;
    case 1:
        if (spans[0].time[0] == 0.0f && spans[0].time[1] == 1.0f) {
            return 0;
        }
        return 1;
    case 2:
        return 1;
    }
    return 1;
}

// The index of the 32-byte graph point at address in the graph's point array.
s32 GetPointGraphItemIndex(PointGraph* graph, s32 address)
{
    return (address - (s32)graph->points) >> 5;
}

// An entry of the search's open list, allocated from the back of memory: the point reached, its
// cost plus straight distance to the goal (the sort key), the cost so far, the entry it was
// reached from, the points on the way (the path's length) and the next entry of the list.
struct SearchNode {
    GraphPoint* point;
    f32 score;
    f32 cost;
    SearchNode* parent;
    s32 depth;
    SearchNode* next;
};

// Whether a point's seen flag was set, setting it.
static inline s32 TestAndMarkSeen(s32* seenFlag)
{
    if (*seenFlag == 0) {
        *seenFlag = 1;
        return 0;
    }
    return 1;
}

// Whether p was already reached by the search (marking it reached); the goal is never marked.
static inline s32 WasSearched(PointGraph* graph, s32* seen, GraphPoint* point, GraphPoint* goal)
{
    if (point == goal) return 0;
    return TestAndMarkSeen(&seen[GetPointGraphItemIndex(graph, (s32)point)]);
}

// The shortest path through the point graph from one point to another (A*: the open list kept
// sorted by cost plus straight distance), written back to front into outPath; maxPath, the room in
// outPath, is not checked. Its scratch memory comes from the back of memory and is given back.
void SearchPointGraph(PointGraph* graph, GraphPoint* from, GraphPoint* goal, s32 maxPath, s32* outCount, GraphPoint** outPath)
{
    SearchNode start;
    SearchNode* open;
    PushBackMemoryMark();
    s32* seen = (s32*)AllocateZeroedBackMemory(graph->pointCount << 2);
    open = 0;
    SearchNode* cur = &start;
    outPath[0] = from;
    start.point = from;
    start.cost = 0.0f;
    start.parent = 0;
    start.depth = 1;
    u128 toGoal = Vu0::Sub(Vu0::Q(from->pos), Vu0::Q(goal->pos));
    start.score = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(toGoal, toGoal)));
    if (from != goal) {
        // Expand the cheapest open node: queue each neighbor not reached yet, sorted by score,
        // until the goal comes off the list.
        do {
            GraphPoint* here = cur->point;
            for (s32 i = 0; i < here->linkCount; i++) {
                GraphLink* link = here->links[i];
                GraphPoint* other = link->a;
                if (other == here) other = link->b;
                if (WasSearched(graph, seen, other, goal)) continue;
                SearchNode* node = (SearchNode*)AllocateBackMemory(sizeof(SearchNode));
                node->point = other;
                f32 cost = cur->cost + link->length;
                node->cost = cost;
                // The straight distance is measured from the point being expanded, not from the
                // neighbor.
                u128 hereToGoal = Vu0::Sub(Vu0::Q(here->pos), Vu0::Q(goal->pos));
                node->parent = cur;
                node->score = cost + Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(hereToGoal, hereToGoal)));
                node->depth = cur->depth + 1;
                // Insert it after every entry that scores no worse.
                SearchNode** prevNext = &open;
                SearchNode* after = open;
                while (after != 0 && !(node->score < after->score)) {
                    prevNext = &after->next;
                    after = after->next;
                }
                node->next = after;
                *prevNext = node;
            }
            cur = open;
            if (cur == 0) break;
            open = cur->next;
        } while (cur->point != goal);
    }
    // Walk back from the goal through the parents to write the path.
    if (cur != 0) {
        *outCount = cur->depth;
        while (cur != 0) {
            outPath[cur->depth - 1] = cur->point;
            cur = cur->parent;
        }
    } else {
        *outCount = 0;
    }
    PopBackMemoryMark();
}

// Shortens a path of points in place: keeps the first and last points and each point after
// which the straight shortcut from the last kept point is blocked (IsPointPathShortcutBlocked),
// repeating while it still shortens. *pathLength is the count.
void SimplifyPointPath(void* tree, s32* pathLength, Vec4** path)
{
    s32 count;
    Vec4** kept;
    Vec4** end;
    Vec4** lastKept;
    Vec4** next;
    Vec4** candidate;
    s32 length;
    Vec4* keptPoint;

    lastKept = path;
    candidate = path + 1;
    next = path + 2;
    PushBackMemoryMark();
    length = *pathLength;
    kept = (Vec4**)AllocateBackMemory(length * sizeof(Vec4*));
    end = path + length;
    kept[0] = path[0];
    count = 1;
    // Keep a point only when the last kept point cannot see past it to the next one.
    while (next < end) {
        if (IsPointPathShortcutBlocked(tree, *lastKept, *next) != 0) {
            keptPoint = *candidate;
            lastKept = candidate;
            candidate = next;
            next++;
            kept[count] = keptPoint;
            count++;
        } else {
            candidate = next;
            next++;
        }
    }
    kept[count] = path[length - 1];
    count++;
    // Shortened: try again on the shorter path.
    if (count < length && count >= 3) {
        SimplifyPointPath(tree, &count, kept);
    }
    CopyMemory(path, kept, count * sizeof(Vec4*));
    *pathLength = count;
    PopBackMemoryMark();
}

// The temporary start and goal points FindPointGraphPath links into the graph: a GraphPoint's
// layout, with its position.
struct PathNode;

struct PathLink {
    PathNode* a;
    PathNode* b;
    f32 length;
};

struct PathNode {
    Vec4 pos;
    s32 count;
    PathLink** links;
    u8 pad18[8];
};

// The size of a link record of PointGraph::links (sizeof(GraphLink)): its two ends and its length.
#define GRAPH_LINK_SIZE 12

// The most points a search's path holds.
#define PATH_SEARCH_MAX 0x80

// The smaller of two counts.
static inline s32 MinOfCounts(s32 a, s32 b)
{
    return a < b ? a : b;
}

// A path from start to goal over the point graph, at most maxOut points written to out; its
// count is returned. Each end is placed in its triangle (snapped onto the graph when outside
// it); a shared triangle is the straight path. Otherwise the start becomes a temporary point
// linked to its triangle's corners, the goal one its triangle's corners link to (their counts
// raised for the search and lowered after), and the search's path is simplified.
s32 FindPointGraphPath(PointGraph* graph, Vec4* start, Vec4* goal, s32 maxOut, Vec4* out)
{
    // Place each end in a triangle, snapping it onto the graph first when it is off it.
    Vec4 startOnGraph;
    Vec4 goalOnGraph;
    PlaneNode* tree = (PlaneNode*)graph->faces;
    PathNode** startTri = (PathNode**)FindPointGraphTriangle(tree, start);
    if (startTri != 0) {
        startOnGraph = *start;
    } else {
        SnapPointToPointGraph(graph, start, &startOnGraph);
        startTri = (PathNode**)FindPointGraphTriangleWithin(tree, &startOnGraph);
    }
    PathNode** goalTri = (PathNode**)FindPointGraphTriangle(tree, goal);
    if (goalTri != 0) {
        goalOnGraph = *goal;
    } else {
        SnapPointToPointGraph(graph, goal, &goalOnGraph);
        goalTri = (PathNode**)FindPointGraphTriangleWithin(tree, &goalOnGraph);
    }
    if (startTri == goalTri) {
        out[0] = startOnGraph;
        out[1] = goalOnGraph;
        return 2;
    }
    // Link the start to its triangle's corners, and the goal's corners to the goal, then search.
    PushBackMemoryMark();
    PathNode** path = (PathNode**)AllocateBackMemory(PATH_SEARCH_MAX * sizeof(PathNode*));
    PathNode startNode;
    PathLink startLinks[3];
    PathNode goalNode;
    PathLink goalLinks[3];
    s32 count;
    PathNode* startPoint = &startNode;
    startNode.pos = startOnGraph;
    startNode.count = 3;
    startNode.links = (PathLink**)AllocateBackMemory(3 * sizeof(PathLink*));
    for (s32 i = 0; i < 3; i++) {
        PathLink* link = &startLinks[i];
        link->a = startPoint;
        PathNode* corner = startTri[i];
        link->b = corner;
        u128 offset = Vu0::Sub(Vu0::Q(startPoint->pos), Vu0::Q(corner->pos));
        Vu0::StoreX(link->length, Vu0::Sqrt(Vu0::DotXY(offset, offset)));
        startNode.links[i] = link;
    }
    goalNode.pos = goalOnGraph;
    goalNode.count = 0;
    goalNode.links = 0;
    s32 c;
    for (c = 0; c < 3; c++) {
        PathLink* link = &goalLinks[c];
        PathNode* corner = goalTri[c];
        link->a = corner;
        link->b = &goalNode;
        u128 offset = Vu0::Sub(Vu0::Q(corner->pos), Vu0::Q(goalNode.pos));
        Vu0::StoreX(link->length, Vu0::Sqrt(Vu0::DotXY(offset, offset)));
        corner->links[corner->count++] = link;
    }
    SearchPointGraph(graph, (GraphPoint*)&startNode, (GraphPoint*)&goalNode, PATH_SEARCH_MAX, &count, (GraphPoint**)path);
    if (count >= 3) {
        SimplifyPointPath(graph->faces, &count, (Vec4**)path);
    }
    s32 written = MinOfCounts(maxOut, count);
    for (s32 i = 0; i < written; i++) {
        out[i] = path[i]->pos;
    }
    // Unlink the goal from its corners again.
    for (c = 0; c < 3; c++) {
        goalTri[c]->count--;
    }
    PopBackMemoryMark();
    return written;
}

// p, when it is outside every face, moved to the nearest point of the nearest link (each link
// taken at p's height); otherwise p itself.
void SnapPointToPointGraph(PointGraph* self, Vec4* p, Vec4* out)
{
    if (FindPointGraphTriangleWithin((PlaneNode*)self->faces, p) != 0) {
        *out = *p;
        return;
    }
    // Off the graph: the nearest point of the nearest link, measured at p's height.
    f32 best = F32_MAX;
    f32 bestT = -1.0f;
    GraphLink* nearest = 0;
    for (s32 i = 0; i < self->outerLinkCount; i++) {
        GraphLink* link = (GraphLink*)(self->links + i * GRAPH_LINK_SIZE);
        Vec4 a = link->a->pos;
        Vec4 b = link->b->pos;
        f32 t;
        f32 d;
        a.z = p->z;
        b.z = p->z;
        MeasurePointToSegment(p, &a, &b, &t, &d);
        if (d < best) {
            bestT = t;
            nearest = link;
            best = d;
        }
    }
    Vec4* b = &nearest->b->pos;
    Vec4* a = &nearest->a->pos;
    Vu0::Vec s = Vu0::Vec::Scalar(1.0f - bestT);
    Vu0::Vec pa = Vu0::Vec::Of(*a);
    Vu0::Vec t = Vu0::Vec::Scalar(bestT);
    Vu0::Vec pb = Vu0::Vec::Of(*b);
    Vu0::Q(*out) = Vu0::MulXSum(pa, s, pb, t).q;
}

// Reads a point graph from the stream: the object properties, then the counts and arrays of its
// points (0x20 bytes each), links (12 bytes), triangles (12 bytes) and their plane tree.
void LoadPointGraph(PointGraphObject* self, Stream8A* in)
{
    PointGraph* graph = &self->graph;
    BufferedStream* stream = (BufferedStream*)in;
    s32 i;
    s32 j;
    LoadObjectProperties(self, in);
    i = 0;
    self->graph.pointCount = ReadBufferedU16(stream);
    graph->points = (GraphPoint*)AllocateZeroedFrontMemory(self->graph.pointCount * sizeof(GraphPoint));
    graph->outerLinkCount = ReadBufferedU16(stream);
    graph->linkCount = ReadBufferedU16(stream) + graph->outerLinkCount;
    graph->links = (u8*)AllocateZeroedFrontMemory(graph->linkCount * GRAPH_LINK_SIZE);
    graph->triCount = ReadBufferedU16(stream);
    graph->tris = (u8*)AllocateZeroedFrontMemory(graph->triCount * sizeof(GraphTri));
    // Each point: its position and its links, with room for one more (the goal link
    // FindPointGraphPath adds to a triangle's corners for one search).
    if (self->graph.pointCount > 0) {
        do {
            GraphPoint* point = &graph->points[i];
            s32 nextPoint = i + 1;
            j = 0;
            ReadBufferedVector3(stream, &point->pos);
            point->linkCount = ReadBufferedU8(stream);
            point->links = (GraphLink**)AllocateFrontMemory((point->linkCount + 1) * sizeof(GraphLink*));
            if (point->linkCount > 0) {
                do {
                    point->links[j] = (GraphLink*)(graph->links + ReadBufferedU16(stream) * GRAPH_LINK_SIZE);
                    j++;
                } while (j < point->linkCount);
            }
            i = nextPoint;
        } while (i < graph->pointCount);
    }
    // Each link's two points and each triangle's three, as indices.
    {
        s32 e;
        for (e = 0; e < graph->linkCount; e++) {
            GraphPoint** end = (GraphPoint**)(graph->links + e * GRAPH_LINK_SIZE);
            for (j = 0; j < 2; j++) {
                *end = &graph->points[ReadBufferedU16(stream)];
                end++;
            }
        }
        for (e = 0; e < graph->triCount; e++) {
            GraphPoint** corner = ((GraphTri*)graph->tris)[e].corner;
            for (j = 0; j < 3; j++) {
                *corner = &graph->points[ReadBufferedU16(stream)];
                corner++;
            }
        }
    }
    // The plane tree: each face's plane and its two sides, below then above (-1 none, another
    // face, or a triangle as -2 - index, tagged with the low bit).
    graph->faceCount = ReadBufferedU16(stream);
    graph->faces = (GraphFace*)AllocateZeroedFrontMemory(graph->faceCount << 5);
    for (s32 e = 0; e < graph->faceCount; e++) {
        s32 side;
        GraphFace* face = (GraphFace*)((u8*)graph->faces + (e << 5));
        ReadBufferedVector3(stream, face);
        face->planeOffset = ReadBufferedFloat(stream);
        side = ReadBufferedS16(stream);
        if (side == -1) {
            face->below = 0;
        } else if (side >= 0) {
            face->below = (u8*)graph->faces + (side << 5);
        } else {
            side += 2;
            side = -side;
            face->below = (void*)((u32)((GraphTri*)graph->tris + side) | 1);
        }
        side = ReadBufferedS16(stream);
        if (side == -1) {
            face->above = 0;
        } else if (side >= 0) {
            face->above = (u8*)graph->faces + (side << 5);
        } else {
            side += 2;
            side = -side;
            face->above = (void*)((u32)((GraphTri*)graph->tris + side) | 1);
        }
    }
    MeasurePointGraphEdges(graph);
}

// Stores each link's length: the distance in the plane (x and y) between its two points.
void MeasurePointGraphEdges(PointGraph* graph)
{
    for (s32 i = 0; i < graph->linkCount; i++) {
        GraphLink* link = (GraphLink*)(graph->links + i * GRAPH_LINK_SIZE);
        u128 d = Vu0::Sub(Vu0::Q(link->a->pos), Vu0::Q(link->b->pos));
        Vu0::StoreX(link->length, Vu0::Sqrt(Vu0::DotXY(d, d)));
    }
}

// Finds a path through the owner's point graph from start to goal, writing up to maxOut points to
// out.
s32 FindOwnerGraphPath(PointGraphObject* self, Vec4* start, Vec4* goal, s32 maxOut, Vec4* out)
{
    return FindPointGraphPath(&self->graph, start, goal, maxOut, out);
}

// Snaps the point to the owner's point graph.
void SnapPointToOwnerGraph(PointGraphObject* self, Vec4* p, Vec4* out)
{
    SnapPointToPointGraph(&self->graph, p, out);
}

// Collects the spans of the segment from-to that lie in the owner graph's plane tree (up to max).
s32 TestOwnerGraphSpan(PointGraphObject* self, Vec4* from, Vec4* to, s32 max, ColliderSpan* out)
{
    return CollectSegmentSpansInPlaneTree((PlaneNode*)self->graph.faces, from, to, max, out);
}

// A matrix copied whole.
static inline void CopyMatrix(Mat3* d, const Mat3* s) { CopyBytes(d, s, sizeof(Mat3)); }

// A step fitted to the graph: the step turned about Z by each of eleven angles in turn (none,
// then half a radian more to either side each time) and scaled, the span from the position to
// its end tested against the graph, and the furthest point reached kept (a whole step ends the
// search). The step becomes the way to that point, divided by the scale.
// The scale is made a vector where the turned matrix is scaled and again for the division after
// the loop (Vu0::ScalarMovedReg and Vu0::ScalarMoved, this function's own under matching/AGENTS.md's named
// exception).
void FitStepToPointGraph(PointGraphObject* self, f32 scale, Vec4* pos, Vec4* step)
{
    Mat3 turn;
    Vec4 end;
    Vec4 reached;
    ColliderSpan span;
    f32 best = -1.0f;
    for (u32 i = 0; i < 11; i++) {
        Mat3 scaled;
        Vec4 scaleVector;
        Mat3 rows;
        BuildAxisAngleMatrix(&g_unitZVector, g_turnAngleSearchOrder[i], &turn);
        Vu0::Vec k;
        k.q = Vu0::ScalarMovedReg(scale);
        *(Vu0::Vec*)&rows.r[0] = Vu0::MulX(Vu0::Vec::Of(turn.r[0]), k);
        Vu0::Q(rows.r[1]) = Vu0::MulX(Vu0::Vec::Of(turn.r[1]), k).q;
        Vu0::Q(rows.r[2]) = Vu0::MulX(Vu0::Vec::Of(turn.r[2]), k).q;
        u128 from = Vu0::Q(*pos);
        Vu0::Q(scaleVector) = k.q;
        CopyMatrix(&scaled, &rows);
        Vu0::Q(end) = Vu0::Add(from, Vu0::Rotate(scaled, Vu0::Q(*step)));
        if (TestOwnerGraphSpan(self, pos, &end, 1, &span) != 0 && best < span.time[1]) {
            best = span.time[1];
            Vu0::Q(reached) = Vu0::Q(span.q[1]);
            if (1.0f <= best) break;
        }
    }
    Vu0::Q(*step) = Vu0::DivX(Vu0::Sub(Vu0::Q(reached), Vu0::Q(*pos)), Vu0::ScalarMoved(scale));
}

// Twice a graph triangle's area seen from above: the z of the cross product of its two edges
// from the first corner, which go through edge1 and edge2.
static inline f32 DoubleTriangleArea(GraphTri* tri, Vec4& edge1, Vec4& edge2)
{
    Vu0::Q(edge1) = Vu0::Sub(Vu0::Vec::Of(tri->corner[1]->pos), Vu0::Vec::Of(tri->corner[0]->pos)).q;
    Vu0::Q(edge2) = Vu0::Sub(Vu0::Vec::Of(tri->corner[2]->pos), Vu0::Vec::Of(tri->corner[0]->pos)).q;
    return edge1.x * edge2.y - edge1.y * edge2.x;
}

// A random point on the graph's triangles: one picked by its area, then a point inside it.
void PickRandomPointOnPointGraph(PointGraphObject* self, Vec4* out)
{
    Vec4 edge1;
    Vec4 edge2;
    GraphTri* tri;
    f32 total = 0.0f;
    s32 i;
    // Pick a triangle with odds by its area (twice the area: the cross product's z).
    for (i = 0; i < self->graph.triCount; i++) {
        tri = (GraphTri*)self->graph.tris + i;
        total += DoubleTriangleArea(tri, edge1, edge2);
    }
    f32 pick = RandomFloatInRange(0.0f, total);
    for (i = 0; i < self->graph.triCount; i++) {
        tri = (GraphTri*)self->graph.tris + i;
        pick -= DoubleTriangleArea(tri, edge1, edge2);
        if (pick < 0.0f) {
            break;
        }
    }
    // A uniform point inside it: fold the square's far half back over the triangle.
    f32 u = RandomFloatInRange(0.0f, 1.0f);
    f32 v = RandomFloatInRange(0.0f, 1.0f);
    if (1.0f < u + v) {
        u = 1.0f - u;
        v = 1.0f - v;
    }
    Vu0::Vec su = Vu0::Vec::Scalar(u);
    Vu0::Vec a = Vu0::Vec::Of(tri->corner[0]->pos);
    Vu0::Vec sv = Vu0::Vec::Scalar(v);
    Vu0::Vec b = Vu0::Vec::Of(tri->corner[1]->pos);
    Vu0::Vec sw = Vu0::Vec::Scalar(1.0f - u - v);
    Vu0::Vec c = Vu0::Vec::Of(tri->corner[2]->pos);
    Vu0::Q(*out) = Vu0::MulXSum3(a, su, b, sv, c, sw).q;
}

// Sets the screen's owner and flushes the data cache when it changes.
void SetScreenOwner(s32 value)
{
    if (g_screenOwner != value) {
        SyncDataCache(0);
        g_screenOwner = value;
    }
}

// Sets the screen's owner to none.
void ClearScreenOwner(s32 owner)
{
    g_screenOwner = 0;
}
