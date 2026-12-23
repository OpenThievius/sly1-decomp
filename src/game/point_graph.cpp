// SPDX-License-Identifier: CC0-1.0
// Point graphs (PointGraphObject), the walkable areas agents path over, and which part of the game has
// the screen.
#include "common.h"
#include "point_graph_object.h"
#include "collider.h"
#include "vu0.h"
#include "plane_node.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/collider_contact.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/point_graph.h"
#include "functions/global_tables.h"
#include "functions/math_helpers.h"
#include "functions/memory_copy.h"
#include "math_constants.h"
#include "kernel_calls.h"
#include "scalar_math.h"
#include "screen_owner.h"

// The turns (radians) FitStepToPointGraph tries, nearest straight ahead first.
f32 g_turnAngleSearchOrder[] = { 0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.5f, -1.5f, 2.0f, -2.0f, 2.5f, -2.5f };
s32 g_screenOwner = SCREEN_OWNER_NONE;

// Set in a plane-tree child that is a triangle.
#define PLANE_CHILD_TRIANGLE 0x1

// Returns the node a plane-tree child is, or null for a triangle.
PlaneNode* GetChildNode(sptr child)
{
    return (child & PLANE_CHILD_TRIANGLE) ? NULL : (PlaneNode*)child;
}

// Returns the triangle a plane-tree child is, or null for a node.
GraphTri* GetChildTriangle(sptr child)
{
    if (child & PLANE_CHILD_TRIANGLE) {
        return (GraphTri*)(child & ~PLANE_CHILD_TRIANGLE);
    }
    return NULL;
}

// Returns the triangle of the plane tree that a point lies in, or null.
GraphTri* FindPointGraphTriangle(PlaneNode* node, Vec4* point)
{
    while (node) {
        f32 height = Vu0::ToFloat(Vu0::Dot(Vu0::Q(*point), Vu0::Q(node->normal))) - node->offset;
        if (height > 1e-4f) {
            GraphTri* triangle = GetChildTriangle(node->above);
            if (triangle) {
                return triangle;
            }
            node = (PlaneNode*)node->above;
        } else {
            GraphTri* triangle = GetChildTriangle(node->below);
            if (triangle) {
                return triangle;
            }
            node = (PlaneNode*)node->below;
        }
    }
    return NULL;
}

// The same, taking a point within 1 of a plane as on both sides of it.
GraphTri* FindPointGraphTriangleNear(PlaneNode* node, Vec4* point)
{
    while (node) {
        f32 height = Vu0::ToFloat(Vu0::Dot(Vu0::Q(*point), Vu0::Q(node->normal))) - node->offset;
        if (!(height < -1.0f)) {
            GraphTri* triangle;
            // Clearly above: only the above side.
            if (height > 1.0f) {
                triangle = GetChildTriangle(node->above);
                if (triangle) {
                    return triangle;
                }
                node = (PlaneNode*)node->above;
                continue;
            }
            // Near the plane: search the above side whole first.
            triangle = GetChildTriangle(node->above);
            if (triangle) {
                return triangle;
            }
            triangle = FindPointGraphTriangleNear((PlaneNode*)node->above, point);
            if (triangle) {
                return triangle;
            }
        }
        // Below or near the plane: go on down the below side.
        GraphTri* triangle = GetChildTriangle(node->below);
        if (triangle) {
            return triangle;
        }
        node = (PlaneNode*)node->below;
    }
    return NULL;
}

// Where a point lies against a plane; within 1 of it counts as on it.
enum PlaneSide {
    PLANE_SIDE_ABOVE = 0,
    PLANE_SIDE_BELOW = 1,
    PLANE_SIDE_ON = 2,
};

// Returns the PlaneSide of a height above a plane.
s32 ClassifyPlaneSide(f32 height)
{
    if (height > 1.0f) {
        return PLANE_SIDE_ABOVE;
    }
    if (height < -1.0f) {
        return PLANE_SIDE_BELOW;
    }
    return PLANE_SIDE_ON;
}

// A part of the segment CollectSegmentSpansInPlaneTree walks with: the node it still has to go down (null
// once it has ended), whether it ended on a triangle (the node over it, or null) and where it starts.
struct SegmentWalkEntry {
    PlaneNode* node;
    PlaneNode* inside;
    f32 t;
};

// The point at t along the segment from a to b.
static inline u128 SegmentPointAt(const Vec4& a, const Vec4& b, f32 t)
{
    return Vu0::MulXSum(Vu0::Q(a), Vu0::Scalar(1.0f - t), Vu0::Q(b), Vu0::Scalar(t));
}

// Finds the parts of the segment from a to b that lie on the graph's triangles, joined where they touch. Writes
// up to max of them to spans and returns their count.
s32 CollectSegmentSpansInPlaneTree(PlaneNode* root, Vec4* a, Vec4* b, s32 max, ColliderSpan* spans)
{
    SegmentWalkEntry cur;
    SegmentWalkEntry stack[32];

    ColliderSpan* span = spans;
    ColliderSpan* last = NULL;
    SegmentWalkEntry* top = stack;
    cur.node = root;
    cur.inside = NULL;
    cur.t = 0.0f;
    top->node = NULL;
    top->inside = NULL;
    top->t = 1.0f;
    for (;;) {
        // The part has ended: on a triangle it becomes a span. Then take the next one off the stack.
        while (!cur.node) {
            if (cur.inside) {
                if (last && cur.t == last->time[1]) {
                    Vu0::Q(last->point[1]) = SegmentPointAt(*a, *b, top->t);
                    last->time[1] = top->t;
                } else {
                    if (span - spans >= max) {
                        return max;
                    }
                    last = span++;
                    last->spanKind = SPAN_KIND_GRAPH_AREA;
                    Vu0::Q(last->point[0]) = SegmentPointAt(*a, *b, cur.t);
                    Vu0::Q(last->point[1]) = SegmentPointAt(*a, *b, top->t);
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
        f32 heightA = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(*a), Vu0::Q(cur.node->normal))) - cur.node->offset;
        f32 heightB = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(*b), Vu0::Q(cur.node->normal))) - cur.node->offset;
        s32 sideA = ClassifyPlaneSide(heightA);
        s32 sideB = ClassifyPlaneSide(heightB);
        // Wholly below (or touching): the below side.
        if ((sideA == PLANE_SIDE_BELOW && sideB != PLANE_SIDE_ABOVE)
            || (sideB == PLANE_SIDE_BELOW && sideA != PLANE_SIDE_ABOVE)) {
            cur.inside = cur.node;
            cur.node = GetChildNode(cur.node->below);
        } else if ((sideA == PLANE_SIDE_ABOVE && sideB != PLANE_SIDE_BELOW)
                   || (sideB == PLANE_SIDE_ABOVE && sideA != PLANE_SIDE_BELOW)) {
            // Wholly above: the above side, a triangle or a node.
            if (GetChildTriangle(cur.node->above)) {
                cur.inside = cur.node;
                cur.node = NULL;
            } else {
                cur.node = (PlaneNode*)cur.node->above;
                cur.inside = NULL;
            }
        } else if (sideA == PLANE_SIDE_ON && sideB == PLANE_SIDE_ON) {
            // Along the plane: the below side.
            cur.inside = cur.node;
            cur.node = GetChildNode(cur.node->below);
        } else {
            // Crossing it: split at the crossing, the far part onto the stack.
            f32 cut = heightA / (heightA - heightB);
            f32 heightAtPart = heightB * cur.t + (1.0f - cur.t) * heightA;
            f32 heightAtPartEnd = heightB * top->t + (1.0f - top->t) * heightA;
            if (cur.t < cut && cut < top->t) {
                top++;
                top->t = cut;
                if (heightAtPart <= 0.0f) {
                    if (GetChildTriangle(cur.node->above)) {
                        top->inside = cur.node;
                        top->node = NULL;
                    } else {
                        top->node = (PlaneNode*)cur.node->above;
                        top->inside = NULL;
                    }
                } else {
                    top->inside = cur.node;
                    top->node = GetChildNode(cur.node->below);
                }
            }
            if (heightAtPart < 0.0f || (heightAtPart == 0.0f && heightAtPartEnd <= 0.0f)) {
                cur.inside = cur.node;
                cur.node = GetChildNode(cur.node->below);
            } else if (GetChildTriangle(cur.node->above)) {
                cur.inside = cur.node;
                cur.node = NULL;
            } else {
                cur.node = (PlaneNode*)cur.node->above;
                cur.inside = NULL;
            }
        }
    }
}

// Whether the straight way between two points leaves the graph.
s32 IsPointPathShortcutBlocked(PlaneNode* tree, Vec4* from, Vec4* to)
{
    ColliderSpan spans[2];
    switch (CollectSegmentSpansInPlaneTree(tree, from, to, 2, spans)) {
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

// Returns a point's index in its graph.
s32 GetGraphPointIndex(PointGraph* graph, GraphPoint* point)
{
    return point - graph->points;
}

// An entry of the search's open list.
struct SearchNode {
    GraphPoint* point;
    f32 score;              // the cost and the straight distance left, which the list is sorted by
    f32 cost;               // the length of the way here
    SearchNode* parent;     // where it was reached from
    s32 depth;              // the points on the way here
    SearchNode* next;
};

// Sets a flag; returns whether it was set already.
static inline s32 TestAndMarkSeen(s32* seenFlag)
{
    if (*seenFlag == 0) {
        *seenFlag = 1;
        return 0;
    }
    return 1;
}

// Whether the search has reached a point before, marking it reached. The goal never counts as reached.
static inline s32 WasSearched(PointGraph* graph, s32* seen, GraphPoint* point, GraphPoint* goal)
{
    if (point == goal) {
        return 0;
    }
    return TestAndMarkSeen(&seen[GetGraphPointIndex(graph, point)]);
}

// Finds the shortest path between two points over the links (A*, the open list kept sorted by score). Writes
// the points to outPath and their count, 0 for no path, to *outCount.
// Bug: maxPath, the room in outPath, is not checked, so a longer path is written past its end.
void SearchPointGraph(PointGraph* graph, GraphPoint* from, GraphPoint* goal, s32 maxPath, s32* outCount, GraphPoint** outPath)
{
    SearchNode start;
    PushBackMemoryMark();
    s32* seen = (s32*)AllocateZeroedBackMemory(graph->pointCount * sizeof(s32));
    SearchNode* open = NULL;
    SearchNode* cur = &start;
    outPath[0] = from;
    start.point = from;
    start.cost = 0.0f;
    start.parent = NULL;
    start.depth = 1;
    u128 toGoal = Vu0::Sub(Vu0::Q(from->pos), Vu0::Q(goal->pos));
    start.score = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(toGoal, toGoal)));
    if (from != goal) {
        do {
            GraphPoint* here = cur->point;
            for (s32 i = 0; i < here->linkCount; i++) {
                GraphLink* link = here->links[i];
                GraphPoint* other = link->a;
                if (other == here) {
                    other = link->b;
                }
                if (WasSearched(graph, seen, other, goal)) {
                    continue;
                }
                SearchNode* node = (SearchNode*)AllocateBackMemory(sizeof(SearchNode));
                node->point = other;
                f32 cost = cur->cost + link->length;
                node->cost = cost;
                // Bug: the distance left is measured from the point being expanded, not from other.
                u128 hereToGoal = Vu0::Sub(Vu0::Q(here->pos), Vu0::Q(goal->pos));
                node->parent = cur;
                node->score = cost + Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(hereToGoal, hereToGoal)));
                node->depth = cur->depth + 1;
                SearchNode** prevNext = &open;
                SearchNode* after = open;
                while (after && !(node->score < after->score)) {
                    prevNext = &after->next;
                    after = after->next;
                }
                node->next = after;
                *prevNext = node;
            }
            cur = open;
            if (!cur) {
                break;
            }
            open = cur->next;
        } while (cur->point != goal);
    }
    // Walk back from the goal through the parents to write the path.
    if (cur) {
        *outCount = cur->depth;
        while (cur) {
            outPath[cur->depth - 1] = cur->point;
            cur = cur->parent;
        }
    } else {
        *outCount = 0;
    }
    PopBackMemoryMark();
}

// Leaves out of a path, in place, the points that a straight way over the graph can pass by, until none is
// left to drop.
void SimplifyPointPath(PlaneNode* tree, s32* pathLength, Vec4** path)
{
    Vec4** lastKept = path;
    Vec4** candidate = path + 1;
    Vec4** next = path + 2;
    PushBackMemoryMark();
    s32 length = *pathLength;
    Vec4** kept = (Vec4**)AllocateBackMemory(length * sizeof(Vec4*));
    Vec4** end = path + length;
    kept[0] = path[0];
    s32 count = 1;
    // Keep a point only when the last kept point cannot see past it to the next one.
    while (next < end) {
        if (IsPointPathShortcutBlocked(tree, *lastKept, *next)) {
            Vec4* point = *candidate;
            lastKept = candidate;
            candidate = next;
            next++;
            kept[count++] = point;
        } else {
            candidate = next;
            next++;
        }
    }
    kept[count++] = path[length - 1];
    // Shortened: try again on the shorter path.
    if (count < length && count >= 3) {
        SimplifyPointPath(tree, &count, kept);
    }
    CopyMemory(path, kept, count * sizeof(Vec4*));
    *pathLength = count;
    PopBackMemoryMark();
}

// The most points a search's path holds.
#define PATH_SEARCH_MAX 128

// Finds a path over the graph from start to goal and writes up to maxOut points of it to out; returns their
// count. An end off the graph is snapped to it. The search runs over the points and links, with each end
// joined to the corners of its triangle.
s32 FindPointGraphPath(PointGraph* graph, Vec4* start, Vec4* goal, s32 maxOut, Vec4* out)
{
    // Place each end in a triangle, snapping it onto the graph first when it is off it.
    Vec4 startOnGraph;
    Vec4 goalOnGraph;
    PlaneNode* tree = graph->planes;
    GraphTri* startTri = FindPointGraphTriangle(tree, start);
    if (startTri) {
        startOnGraph = *start;
    } else {
        SnapPointToPointGraph(graph, start, &startOnGraph);
        startTri = FindPointGraphTriangleNear(tree, &startOnGraph);
    }
    GraphTri* goalTri = FindPointGraphTriangle(tree, goal);
    if (goalTri) {
        goalOnGraph = *goal;
    } else {
        SnapPointToPointGraph(graph, goal, &goalOnGraph);
        goalTri = FindPointGraphTriangleNear(tree, &goalOnGraph);
    }
    if (startTri == goalTri) {
        out[0] = startOnGraph;
        out[1] = goalOnGraph;
        return 2;
    }
    // Link the start to its triangle's corners, and the goal's corners to the goal, then search.
    PushBackMemoryMark();
    GraphPoint** path = (GraphPoint**)AllocateBackMemory(PATH_SEARCH_MAX * sizeof(GraphPoint*));
    GraphPoint startNode;
    GraphLink startLinks[3];
    GraphPoint goalNode;
    GraphLink goalLinks[3];
    s32 count;
    GraphPoint* startPoint = &startNode;
    startNode.pos = startOnGraph;
    startNode.linkCount = 3;
    startNode.links = (GraphLink**)AllocateBackMemory(3 * sizeof(GraphLink*));
    for (s32 i = 0; i < 3; i++) {
        GraphLink* link = &startLinks[i];
        link->a = startPoint;
        GraphPoint* corner = startTri->corner[i];
        link->b = corner;
        u128 offset = Vu0::Sub(Vu0::Q(startPoint->pos), Vu0::Q(corner->pos));
        Vu0::StoreX(link->length, Vu0::Sqrt(Vu0::DotXY(offset, offset)));
        startNode.links[i] = link;
    }
    goalNode.pos = goalOnGraph;
    goalNode.linkCount = 0;
    goalNode.links = NULL;
    s32 c;
    for (c = 0; c < 3; c++) {
        GraphLink* link = &goalLinks[c];
        GraphPoint* corner = goalTri->corner[c];
        link->a = corner;
        link->b = &goalNode;
        u128 offset = Vu0::Sub(Vu0::Q(corner->pos), Vu0::Q(goalNode.pos));
        Vu0::StoreX(link->length, Vu0::Sqrt(Vu0::DotXY(offset, offset)));
        corner->links[corner->linkCount++] = link;
    }
    SearchPointGraph(graph, &startNode, &goalNode, PATH_SEARCH_MAX, &count, path);
    if (count >= 3) {
        SimplifyPointPath(graph->planes, &count, (Vec4**)path);
    }
    s32 written = MinInt(maxOut, count);
    for (s32 i = 0; i < written; i++) {
        out[i] = path[i]->pos;
    }
    // Unlink the goal from its corners again.
    for (c = 0; c < 3; c++) {
        goalTri->corner[c]->linkCount--;
    }
    PopBackMemoryMark();
    return written;
}

// Finds the place on the graph nearest to p: p itself when it is on the graph, otherwise a point of the outline.
void SnapPointToPointGraph(PointGraph* self, Vec4* p, Vec4* out)
{
    if (FindPointGraphTriangleNear(self->planes, p)) {
        *out = *p;
        return;
    }
    // Off the graph: the nearest point of the nearest link, measured at p's height.
    f32 best = F32_MAX;
    f32 bestT = -1.0f;
    GraphLink* nearest = NULL;
    for (s32 i = 0; i < self->outerLinkCount; i++) {
        GraphLink* link = &self->links[i];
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
    const Vec4& b = nearest->b->pos;
    const Vec4& a = nearest->a->pos;
    Vu0::Vec weightA = Vu0::Vec::Scalar(1.0f - bestT);
    Vu0::Vec posA = Vu0::Vec::Of(a);
    Vu0::Vec weightB = Vu0::Vec::Scalar(bestT);
    Vu0::Vec posB = Vu0::Vec::Of(b);
    Vu0::Q(*out) = Vu0::MulXSum(posA, weightA, posB, weightB).q;
}

// Reads the graph from the level stream.
void LoadPointGraph(PointGraphObject* self, BufferedStream* stream)
{
    PointGraph* graph = &self->graph;
    LoadObjectProperties(self, stream);
    graph->pointCount = ReadStreamU16(stream);
    graph->points = (GraphPoint*)AllocateZeroedFrontMemory(graph->pointCount * sizeof(GraphPoint));
    graph->outerLinkCount = ReadStreamU16(stream);
    graph->linkCount = ReadStreamU16(stream) + graph->outerLinkCount;
    graph->links = (GraphLink*)AllocateZeroedFrontMemory(graph->linkCount * sizeof(GraphLink));
    graph->triCount = ReadStreamU16(stream);
    graph->tris = (GraphTri*)AllocateZeroedFrontMemory(graph->triCount * sizeof(GraphTri));
    // Room for one more link: FindPointGraphPath joins the goal to its corners.
    for (s32 i = 0; i < graph->pointCount; i++) {
        GraphPoint* point = &graph->points[i];
        ReadStreamVector3(stream, &point->pos);
        point->linkCount = ReadStreamU8(stream);
        point->links = (GraphLink**)AllocateFrontMemory((point->linkCount + 1) * sizeof(GraphLink*));
        for (s32 j = 0; j < point->linkCount; j++) {
            point->links[j] = &graph->links[ReadStreamU16(stream)];
        }
    }
    s32 e;
    s32 j;
    for (e = 0; e < graph->linkCount; e++) {
        GraphPoint** end = &graph->links[e].a;
        for (j = 0; j < 2; j++) {
            *end++ = &graph->points[ReadStreamU16(stream)];
        }
    }
    for (e = 0; e < graph->triCount; e++) {
        GraphPoint** corner = graph->tris[e].corner;
        for (j = 0; j < 3; j++) {
            *corner++ = &graph->points[ReadStreamU16(stream)];
        }
    }
    // The planes, each with its two children: -1 for none, a node's index, or -2 less a triangle's index.
    graph->planeCount = ReadStreamU16(stream);
    graph->planes = (PlaneNode*)AllocateZeroedFrontMemory(graph->planeCount * sizeof(PlaneNode));
    for (s32 e = 0; e < graph->planeCount; e++) {
        PlaneNode* plane = &graph->planes[e];
        ReadStreamVector3(stream, &plane->normal);
        plane->offset = ReadStreamFloat(stream);
        s32 side = ReadStreamS16(stream);
        if (side == -1) {
            plane->below = 0;
        } else if (side >= 0) {
            plane->below = (sptr)(graph->planes + side);
        } else {
            side = -(side + 2);
            plane->below = (sptr)(graph->tris + side) | PLANE_CHILD_TRIANGLE;
        }
        side = ReadStreamS16(stream);
        if (side == -1) {
            plane->above = 0;
        } else if (side >= 0) {
            plane->above = (sptr)(graph->planes + side);
        } else {
            side = -(side + 2);
            plane->above = (sptr)(graph->tris + side) | PLANE_CHILD_TRIANGLE;
        }
    }
    MeasurePointGraphLinks(graph);
}

// Works out each link's length on the ground plane.
void MeasurePointGraphLinks(PointGraph* graph)
{
    for (s32 i = 0; i < graph->linkCount; i++) {
        GraphLink* link = &graph->links[i];
        u128 d = Vu0::Sub(Vu0::Q(link->a->pos), Vu0::Q(link->b->pos));
        Vu0::StoreX(link->length, Vu0::Sqrt(Vu0::DotXY(d, d)));
    }
}

// The same functions on an object's graph.
s32 FindPointGraphObjectPath(PointGraphObject* self, Vec4* start, Vec4* goal, s32 maxOut, Vec4* out)
{
    return FindPointGraphPath(&self->graph, start, goal, maxOut, out);
}

void SnapPointToPointGraphObject(PointGraphObject* self, Vec4* p, Vec4* out)
{
    SnapPointToPointGraph(&self->graph, p, out);
}

s32 CollectPointGraphObjectSpans(PointGraphObject* self, Vec4* from, Vec4* to, s32 max, ColliderSpan* out)
{
    return CollectSegmentSpansInPlaneTree(self->graph.planes, from, to, max, out);
}

static inline void CopyMatrix(Mat3* d, const Mat3* s) { CopyBytes(d, s, sizeof(Mat3)); }

// Fits a step from pos to the graph: tries the step turned by each angle of g_turnAngleSearchOrder, scaled
// by scale, and keeps the one that stays on the graph farthest. The step becomes the way to where it leaves
// the graph, over the scale.
// Bug: when no turn crosses the graph, the step is taken from a point that was never set.
void FitStepToPointGraph(PointGraphObject* self, f32 scale, Vec4* pos, Vec4* step)
{
    Mat3 turn;
    Vec4 end;
    Vec4 reached;
    ColliderSpan span;
    f32 best = -1.0f;
    for (u32 i = 0; i < ARRAY_COUNT(g_turnAngleSearchOrder); i++) {
        Mat3 scaled;
        Vec4 scaleVector;
        Mat3 rows;
        BuildAxisAngleMatrix(&g_unitZVector, g_turnAngleSearchOrder[i], &turn);
        Vu0::Vec k;
        k.q = Vu0::FromGprFloat(scale);
        *(Vu0::Vec*)&rows.r[0] = Vu0::MulX(Vu0::Vec::Of(turn.r[0]), k);
        Vu0::Q(rows.r[1]) = Vu0::MulX(Vu0::Vec::Of(turn.r[1]), k).q;
        Vu0::Q(rows.r[2]) = Vu0::MulX(Vu0::Vec::Of(turn.r[2]), k).q;
        u128 from = Vu0::Q(*pos);
        Vu0::Q(scaleVector) = k.q;
        CopyMatrix(&scaled, &rows);
        Vu0::Q(end) = Vu0::Add(from, Vu0::Rotate(scaled, Vu0::Q(*step)));
        if (CollectPointGraphObjectSpans(self, pos, &end, 1, &span) && best < span.time[1]) {
            best = span.time[1];
            reached = span.point[1];
            if (best >= 1.0f) {
                break;
            }
        }
    }
    Vu0::Q(*step) = Vu0::DivX(Vu0::Sub(Vu0::Q(reached), Vu0::Q(*pos)), Vu0::ScalarFromGpr(scale));
}

// Twice a triangle's area seen from above, with its two edges from the first corner.
static inline f32 DoubleTriangleArea(GraphTri* tri, Vec4& edge1, Vec4& edge2)
{
    Vu0::Q(edge1) = Vu0::Sub(Vu0::Vec::Of(tri->corner[1]->pos), Vu0::Vec::Of(tri->corner[0]->pos)).q;
    Vu0::Q(edge2) = Vu0::Sub(Vu0::Vec::Of(tri->corner[2]->pos), Vu0::Vec::Of(tri->corner[0]->pos)).q;
    return edge1.x * edge2.y - edge1.y * edge2.x;
}

// Picks a random point on the graph, evenly spread over its triangles.
void PickRandomPointOnPointGraph(PointGraphObject* self, Vec4* out)
{
    Vec4 edge1;
    Vec4 edge2;
    GraphTri* tri;
    f32 total = 0.0f;
    s32 i;
    // A triangle, by its share of the area.
    for (i = 0; i < self->graph.triCount; i++) {
        tri = &self->graph.tris[i];
        total += DoubleTriangleArea(tri, edge1, edge2);
    }
    f32 pick = RandomFloatInRange(0.0f, total);
    for (i = 0; i < self->graph.triCount; i++) {
        tri = &self->graph.tris[i];
        pick -= DoubleTriangleArea(tri, edge1, edge2);
        if (pick < 0.0f) {
            break;
        }
    }
    // A point in it: a pair of weights past the triangle's far edge is folded back.
    f32 u = RandomFloatInRange(0.0f, 1.0f);
    f32 v = RandomFloatInRange(0.0f, 1.0f);
    if (u + v > 1.0f) {
        u = 1.0f - u;
        v = 1.0f - v;
    }
    Vu0::Vec weight0 = Vu0::Vec::Scalar(u);
    Vu0::Vec corner0 = Vu0::Vec::Of(tri->corner[0]->pos);
    Vu0::Vec weight1 = Vu0::Vec::Scalar(v);
    Vu0::Vec corner1 = Vu0::Vec::Of(tri->corner[1]->pos);
    Vu0::Vec weight2 = Vu0::Vec::Scalar(1.0f - u - v);
    Vu0::Vec corner2 = Vu0::Vec::Of(tri->corner[2]->pos);
    Vu0::Q(*out) = Vu0::MulXSum3(corner0, weight0, corner1, weight1, corner2, weight2).q;
}

// Hands the screen over to another part of the game (ScreenOwner), once the data cache is written back.
void SetScreenOwner(s32 owner)
{
    if (g_screenOwner != owner) {
        SyncCache(CACHE_WRITE_BACK_DATA);
        g_screenOwner = owner;
    }
}

// Leaves the screen without an owner, whoever had it.
void ClearScreenOwner(s32 owner)
{
    g_screenOwner = SCREEN_OWNER_NONE;
}
