// SPDX-License-Identifier: CC0-1.0
// The spans of a segment, still or swept with a radius, inside colliders: their face trees, or their spheres.
#include "common.h"
#include "vu0.h"
#include "collider.h"
#include "fpu.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/global_tables.h"
#include "functions/heap.h"
#include "functions/memory_set.h"
#include "functions/sort.h"
#include "functions/vector_math.h"
#include "functions/face_tree.h"
#include "math_constants.h"
#include "mesh_collision.h"
#include "scalar_math.h"

// An end of a span, as MergeOverlappingSpans sorts them.
struct SpanEnd {
    f32 time;
    s32 isExit;             // 0 where the segment enters, 1 where it leaves
    Vec4 point;
    Vec4 normal;
};

// Returns which of the listed colliders the segment meets first, or null when it meets none. *out (optional)
// receives the span inside it. With NEAREST_SPAN_SKIP_START, a collider the segment starts inside of counts only
// where the segment enters it again.
Collider* FindFirstColliderOnSegment(s32 flags, Vec4* from, Vec4* to, s32 count, Collider** list, ColliderSpan* out)
{
    f32 nearestTime = F32_MAX;
    Collider* nearest = NULL;
    ColliderSpan spans[2];
    for (s32 i = 0; i < count; i++) {
        Collider* candidate = list[i];
        s32 spanCount = CollectColliderSpans(candidate, from, to, ARRAY_COUNT(spans), spans);
        s32 chosen = FindFirstCountedSpan(flags, spanCount, spans);
        if (chosen < spanCount && spans[chosen].time[0] < nearestTime) {
            nearestTime = spans[chosen].time[0];
            nearest = candidate;
            if (out) {
                *out = spans[chosen];
            }
        }
    }
    return nearest;
}

// Collects the spans of the segment inside any of the listed colliders that can be touched, at most max,
// and merges the overlapping ones. Returns their number.
s32 CollectSpansOfColliders(Vec4* from, Vec4* to, s32 count, Collider** list, s32 max, ColliderSpan* out)
{
    s32 total = 0;
    for (s32 i = 0; i < count; i++) {
        Collider* collider = list[i];
        if (collider->bodyUntouchable || collider->partUntouchable) {
            continue;
        }
        s32 added = CollectColliderSpans(collider, from, to, max - total, &out[total]);
        if (added != 0) {
            if (total != 0) {
                added = MergeOverlappingSpans(total + added, out);
            }
            total = added;
        }
    }
    return total;
}

// Collects the spans of the segment inside the collider's mesh or sphere, at most max. Returns their
// number.
s32 CollectColliderSpans(Collider* self, Vec4* from, Vec4* to, s32 max, ColliderSpan* out)
{
    if (self->tree.nodes) {
        return CollectFaceTreeSpans(self->tree.nodes, from, to, NULL, max, out);
    }
    if (self->isSphere) {
        return CollectSphereSpans(&self->worldPos, from, to, self->sphereRadius, max, out);
    }
    return 0;
}

// Like CollectColliderSpans, but with a cut of the collider's tree near the segment, null for a sphere.
s32 CollectColliderSpansInCut(Collider* self, FaceTreeNode* cut, Vec4* from, Vec4* to, s32 max, ColliderSpan* out)
{
    if (cut) {
        return CollectFaceTreeSpans(cut, from, to, NULL, max, out);
    }
    if (self->isSphere) {
        return CollectSphereSpans(&self->worldPos, from, to, self->sphereRadius, max, out);
    }
    return 0;
}

// Collects the spans of the segment, swept with radius, inside the collider's mesh or sphere, at most max.
// Returns their number.
s32 CollectSweptColliderSpans(Collider* self, Vec4* from, Vec4* to, f32 radius, s32 max, ColliderSpan* out)
{
    if (self->tree.nodes) {
        return CollectSweptTreeSpans(&self->tree, &self->meshCopy, from, to, max, out, radius);
    }
    if (self->isSphere) {
        return CollectSweptSphereSpans(&self->worldPos, from, to, max, out, self->sphereRadius, radius);
    }
    return 0;
}

// Fills in the span of the segment between two times where it crosses the sphere around center.
static inline void WriteSphereSpan(const Vec4* center, const Vec4* from, const Vec4* to, f32* times, ColliderSpan* out)
{
    for (s32 i = 0; i < 2; i++) {
        f32 time = times[i];
        out->time[i] = time;
        Vu0::Q(out->point[i]) = Vu0::PointBetweenEndFirst(*from, *to, time);
        Vu0::Q(out->normal[i]) = Vu0::Sub(Vu0::Vec::Of(out->point[i]), Vu0::Vec::Of(*center)).q;
        Vu0::Q(out->normal[i]) = Vu0::NormalizeOr(Vu0::Vec::Of(out->normal[i]), Vu0::Vec::Of(g_unitXVector)).q;
    }
    out->spanKind = SPAN_KIND_SPHERE;
}

// Sets up the quadratic A t^2 + B t + C = 0 for the times at which the line from + t motion crosses a sphere, from
// |fromCenter + t motion|^2 = radius^2; fromCenter is from less the sphere's center. Returns its discriminant, below 0
// for a miss.
static inline f32 ComputeSphereDiscriminant(const Vec4& motion, const Vec4& fromCenter, f32 radius, f32* quadA, f32* quadB)
{
    f32 quadC = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(fromCenter), Vu0::Q(fromCenter))) - radius * radius;
    f32 halfB = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(motion), Vu0::Q(fromCenter)));
    *quadA = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(motion), Vu0::Q(motion)));
    *quadB = 2.0f * halfB;
    return *quadB * *quadB - *quadA * (quadC * 4.0f);
}

// Finds the span of the whole line through from and to inside a sphere, its times as fractions of the segment
// that may lie beyond its ends. Returns 0 for a miss.
s32 FindSegmentSphereSpan(const Vec4* center, const Vec4* from, const Vec4* to, f32 radius, s32 max, ColliderSpan* out)
{
    if (max <= 0) {
        return 0;
    }
    Vec4 motion;
    Vec4 fromCenter;
    f32 times[2];
    Vu0::Q(motion) = Vu0::Sub(Vu0::Q(*to), Vu0::Q(*from));
    Vu0::Q(fromCenter) = Vu0::Sub(Vu0::Q(*from), Vu0::Q(*center));
    f32 quadA;
    f32 quadB;
    f32 discriminant = ComputeSphereDiscriminant(motion, fromCenter, radius, &quadA, &quadB);
    if (discriminant < 0.0001f) {
        return 0;
    }
    discriminant = Fpu::Sqrt(discriminant);
    times[0] = (-quadB - discriminant) / (2.0f * quadA);
    times[1] = (-quadB + discriminant) / (2.0f * quadA);
    WriteSphereSpan(center, from, to, times, out);
    return 1;
}

// Finds the span of the segment inside a sphere, like FindSegmentSphereSpan, but cut to the segment's ends.
s32 CollectSphereSpans(Vec4* center, Vec4* from, Vec4* to, f32 radius, s32 max, ColliderSpan* out)
{
    if (max <= 0) {
        return 0;
    }
    Vec4 motion;
    Vec4 fromCenter;
    f32 times[2];
    Vu0::Q(motion) = Vu0::Sub(Vu0::Q(*to), Vu0::Q(*from));
    Vu0::Q(fromCenter) = Vu0::Sub(Vu0::Q(*from), Vu0::Q(*center));
    f32 quadA;
    f32 quadB;
    f32 discriminant = ComputeSphereDiscriminant(motion, fromCenter, radius, &quadA, &quadB);
    if (discriminant < 0.0001f) {
        return 0;
    }
    discriminant = Fpu::Sqrt(discriminant);
    f32 entryTime = (-quadB - discriminant) / (2.0f * quadA);
    f32 exitTime = (-quadB + discriminant) / (2.0f * quadA);
    times[0] = entryTime;
    times[1] = exitTime;
    if (entryTime < 0.0f && exitTime < 0.0f) {
        return 0;
    }
    if (entryTime > 1.0f && exitTime > 1.0f) {
        return 0;
    }
    times[0] = MaxF(0.0f, times[0]);
    times[1] = Lesser(times[1], 1.0f);
    WriteSphereSpan(center, from, to, times, out);
    return 1;
}

// Collects the span inside a sphere of a segment swept with radius sweepRadius: that of the segment moved up
// to that far toward the sphere's center.
s32 CollectSweptSphereSpans(Vec4* center, Vec4* from, Vec4* to, s32 max, ColliderSpan* out, f32 radius, f32 sweepRadius)
{
    Vec4 nearest;
    Vec4 offset;
    Vec4 movedFrom;
    Vec4 movedTo;
    f32 nearestTime;
    f32 distance;
    MeasurePointToSegment(center, from, to, &nearestTime, &distance);
    Vu0::Q(nearest) = Vu0::PointBetween(*from, *to, nearestTime);
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*center), Vu0::Q(nearest));
    ClampVectorLength(&offset, &offset, sweepRadius);
    Vu0::Q(movedFrom) = Vu0::Add(Vu0::Q(*from), Vu0::Q(offset));
    Vu0::Q(movedTo) = Vu0::Add(Vu0::Q(*to), Vu0::Q(offset));
    return CollectSphereSpans(center, &movedFrom, &movedTo, radius, max, out);
}

// Exchanges a span's two ends (its times and params).
static inline void SwapSpanEnds(ColliderSpan* span)
{
    Swap(span->time[0], span->time[1]);
    Swap(span->param[0], span->param[1]);
}

// Finds the span of the segment c to d (a mesh's edge) inside the path of a sphere swept from a to b, without its
// round ends: a cylinder with flat ends. time is along c-d, param along a-b. Returns 0 for a miss.
// Bug: when the two are parallel, closestTime and closestParam are used without being set.
s32 IntersectSegmentWithCylinder(Vec4* a, Vec4* b, Vec4* c, Vec4* d, f32 radius, s32 max, ColliderSpan* out)
{
    if (max == 0) {
        return 0;
    }
    Vec4 cd;
    Vec4 ab;
    Vec4 offset;    // from c to a; at the end, from a to a point of the span
    Vec4 normal;
    Vec4 cross;
    Vec4 across;
    Vec4 axis;
    f32 closestTime;
    f32 closestParam;
    // The two lines' common normal and, unless they are parallel, their closest approach:
    // closestTime along c-d, closestParam along a-b, the normal turned to point from c-d toward a.
    Vu0::Q(cd) = Vu0::Sub(Vu0::Q(*d), Vu0::Q(*c));
    Vu0::Q(ab) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*a), Vu0::Q(*c));
    Vu0::Q(normal) = Vu0::Cross(Vu0::Q(cd), Vu0::Q(ab));
    f32 normalSq = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(normal), Vu0::Q(normal)));
    if (!(normalSq < 0.0001f)) {
        Vu0::Q(cross) = Vu0::Cross(Vu0::Q(offset), Vu0::Q(ab));
        closestTime = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(cross), Vu0::Q(normal))) / normalSq;
        Vu0::Q(cross) = Vu0::Cross(Vu0::Q(offset), Vu0::Q(cd));
        f32 side = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(normal)));
        closestParam = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(cross), Vu0::Q(normal))) / normalSq;
        if (side < 0.0f) {
            Vu0::Q(normal) = Vu0::Negate(Vu0::Q(normal));
        }
    }
    Vu0::Set(normal, Vu0::NormalizeOr(Vu0::Q(normal), Vu0::Q(g_unitZVector)));
    // Lines further apart than the radius miss.
    f32 gap = Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(normal)));
    if (radius < gap) {
        return 0;
    }
    // The unit direction square to both the normal and a-b.
    Vu0::V(across) = Vu0::Cross(Vu0::Vec::Of(normal), Vu0::Vec::Of(ab));
    Vu0::Set(across, Vu0::NormalizeOr(Vu0::Vec::Of(across), Vu0::Vec::Of(g_unitYVector)));
    // How far either side of the closest approach c-d stays inside the cylinder, as times along c-d
    // and params along a-b.
    f32 halfSpan = Fpu::Sqrt(radius * radius - gap * gap) / Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(cd), Vu0::Q(across)));
    f32 cdDotAb = Vu0::ToFloat(Vu0::Dot(Vu0::Q(cd), Vu0::Q(ab)));
    f32 abDotAb = Vu0::ToFloat(Vu0::Dot(Vu0::Q(ab), Vu0::Q(ab)));
    out->time[0] = closestTime - halfSpan;
    out->time[1] = closestTime + halfSpan;
    f32 halfParam = halfSpan * cdDotAb / abDotAb;
    out->param[0] = closestParam - halfParam;
    out->param[1] = closestParam + halfParam;
    // Cut the span to the cylinder's own segment a-b (param 0 to 1).
    if (out->param[1] < out->param[0]) {
        SwapSpanEnds(out);
    }
    if (out->param[1] < 0.0f || out->param[0] > 1.0f) {
        return 0;
    }
    if (out->param[1] - out->param[0] > 0.0001f) {
        f32 startCut = out->param[0] / (out->param[0] - out->param[1]);
        if (startCut > 0.0f && startCut < 1.0f) {
            out->param[0] = Lerp(startCut, out->param[0], out->param[1]);
            out->time[0] = Lerp(startCut, out->time[0], out->time[1]);
        }
        f32 endCut = (out->param[0] - 1.0f) / (out->param[0] - out->param[1]);
        if (endCut > 0.0f && endCut < 1.0f) {
            out->param[1] = Lerp(endCut, out->param[0], out->param[1]);
            out->time[1] = Lerp(endCut, out->time[0], out->time[1]);
        }
    }
    // Then to the edge c-d (time 0 to 1).
    if (out->time[0] > out->time[1]) {
        SwapSpanEnds(out);
    }
    if (out->time[1] < 0.0f || out->time[0] > 1.0f) {
        return 0;
    }
    if (out->time[1] - out->time[0] > 0.0001f) {
        f32 startCut = out->time[0] / (out->time[0] - out->time[1]);
        if (startCut > 0.0f && startCut < 1.0f) {
            out->time[0] = Lerp(startCut, out->time[0], out->time[1]);
            out->param[0] = Lerp(startCut, out->param[0], out->param[1]);
        }
        f32 endCut = (out->time[0] - 1.0f) / (out->time[0] - out->time[1]);
        if (endCut > 0.0f && endCut < 1.0f) {
            out->time[1] = Lerp(endCut, out->time[0], out->time[1]);
            out->param[1] = Lerp(endCut, out->param[0], out->param[1]);
        }
    }
    // The points and their normals: along the axis at the cylinder's ends, else square to it.
    // Bug: the point where it leaves is tested with the param of the one where it enters.
    axis = ab;
    Vu0::Set(axis, Vu0::NormalizeOr(Vu0::Q(axis), Vu0::Q(g_unitXVector)));
    for (s32 i = 0; i < 2; i++) {
        Vu0::Q(out->point[i]) = Vu0::PointBetweenAsVec(*c, *d, out->time[i]).q;
        if (out->param[0] == 0.0f) {
            Vu0::Q(out->normal[i]) = Vu0::Negate(Vu0::Vec::Of(axis)).q;
        } else if (out->param[0] == 1.0f) {
            out->normal[i] = axis;
        } else {
            Vu0::Q(offset) = Vu0::Sub(Vu0::Vec::Of(out->point[i]), Vu0::Vec::Of(*a)).q;
            SplitVectorAlongAxis(&offset, &axis, NULL, &out->normal[i]);
            Vu0::Q(out->normal[i]) = Vu0::NormalizeOr(Vu0::Vec::Of(out->normal[i]), Vu0::Vec::Of(g_unitZVector)).q;
        }
    }
    out->spanKind = SPAN_KIND_CYLINDER;
    return 1;
}

// The order of span ends in time, those that enter before those that leave at the same time, so that spans
// that touch are merged.
s32 CompareSpanEnds(SpanEnd* a, SpanEnd* b)
{
    f32 difference = a->time - b->time;
    if (difference < -0.0001f) {
        return -1;
    }
    if (difference > 0.0001f) {
        return 1;
    }
    return a->isExit - b->isExit;
}

// Merges the overlapping spans of an array in place. Returns the number left.
s32 MergeOverlappingSpans(s32 count, ColliderSpan* spans)
{
    PushBackMemoryMark();
    SpanEnd* ends = (SpanEnd*)AllocateBackMemory(count * 2 * sizeof(SpanEnd));
    SpanEnd* end = ends;
    for (s32 i = 0; i < count; i++) {
        for (s32 j = 0; j < 2; j++) {
            end->isExit = j;
            end->time = spans[i].time[j];
            end->point = spans[i].point[j];
            end->normal = spans[i].normal[j];
            end++;
        }
    }

    SortElements(ends, count * 2, sizeof(SpanEnd), (ElementCompareFn)CompareSpanEnds);

    // A merged span runs from the first span to open to the last to close.
    ColliderSpan* merged = spans;
    SpanEnd* lastEnd = end;
    s32 openCount = 0;
    for (end = ends; end < lastEnd; end++) {
        if (end->isExit == 0) {
            openCount++;
            if (openCount == 1) {
                merged->time[0] = end->time;
                merged->point[0] = end->point;
                merged->normal[0] = end->normal;
                merged->spanKind = SPAN_KIND_MERGED;
            }
        } else {
            openCount--;
            if (openCount == 0) {
                merged->time[1] = end->time;
                merged->point[1] = end->point;
                merged->normal[1] = end->normal;
                merged++;
            }
        }
    }

    PopBackMemoryMark();
    return merged - spans;
}

// Turns the times of spans, which are along a mesh's edge, into times along the swept segment (their params), the
// earlier first.
static inline void SetTimesFromParams(ColliderSpan* spans, s32 count)
{
    ColliderSpan* spansEnd = spans + count;
    for (; spans < spansEnd; spans++) {
        spans->time[0] = spans->param[0];
        spans->time[1] = spans->param[1];
        if (spans->time[1] < spans->time[0]) {
            Swap(spans->time[0], spans->time[1]);
        }
    }
}

// Collects the spans of a segment swept with radius inside a mesh, at most max: those of the segment itself,
// merged with where the mesh's edges cross the cylinder around it. Returns their number.
s32 CollectSweptTreeSpans(MeshTree* tree, CollisionMesh* mesh, Vec4* from, Vec4* to, s32 max, ColliderSpan* out, f32 radius)
{
    s32 total;
    if (max == 0) {
        return 0;
    }
    PushBackMemoryMark();
    // Cut the tree at a sphere that holds the whole sweep.
    Vec4 mid;
    Vu0::Q(mid) = Vu0::PointBetween(*from, *to, 0.5f);
    f32 len = Vu0::Distance(*from, *to);
    FaceTreeNode* reachedEnd = (FaceTreeNode*)AllocateBackMemory(tree->cutNodeCapacity * sizeof(FaceTreeNode));
    FaceTreeNode* reached = reachedEnd;
    switch (ClassifySphereInFaceTree(tree->nodes, &mid, len * 0.5f + radius, &reachedEnd)) {
    case FACE_TREE_OUTSIDE:
        total = 0;
        break;
    case FACE_TREE_INSIDE:
        FillMemory(out, 0, sizeof(ColliderSpan));
        out->point[0] = *from;
        out->point[1] = *to;
        out->time[1] = 1.0f;
        total = 1;
        break;
    case FACE_TREE_CUT:
    default: {
        s32 i;
        s32 reachedCount = reachedEnd - reached;
        total = CollectFaceTreeSpans(reachedEnd - 1, from, to, NULL, max, out);
        for (i = 0; i < reachedCount; i++) {
            reached[i].face->flags |= MESH_FACE_SWEEP_REACHED;
        }
        for (i = 0; i < reachedCount; i++) {
            MeshFace* face = reached[i].face;
            if (face->flags & MESH_FACE_SWEEP_EDGES_TESTED) {
                continue;
            }
            face->flags |= MESH_FACE_SWEEP_EDGES_TESTED;
            // The edges to the other faces the sweep reaches.
            for (MeshEdge* edge = face->edges; edge; edge = edge->next) {
                MeshFace* neighbor = &mesh->faces[edge->face[1]];
                if (!(neighbor->flags & MESH_FACE_SWEEP_REACHED)) {
                    continue;
                }
                s32 added = IntersectSegmentWithCylinder(from, to, &mesh->verts[edge->v[0]], &mesh->verts[edge->v[1]],
                                                         radius, max - total, &out[total]);
                if (added > 0) {
                    SetTimesFromParams(&out[total], added);
                    total = MergeOverlappingSpans(total + added, out);
                }
            }
        }
        for (i = 0; i < reachedCount; i++) {
            reached[i].face->flags &= ~(MESH_FACE_SWEEP_REACHED | MESH_FACE_SWEEP_EDGES_TESTED);
        }
        break;
    }
    }
    PopBackMemoryMark();
    return total;
}

// Unused.
extern const f32 g_unusedSpanLimit = F32_MAX;
