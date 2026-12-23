// SPDX-License-Identifier: CC0-1.0
// The spans of a segment, still or swept with a radius, inside colliders: their face trees, or their spheres.
#include "common.h"
#include "vu0.h"
#include "collider.h"
#include "controllable.h"
#include "fpu.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/global_tables.h"
#include "functions/heap.h"
#include "functions/memory_set.h"
#include "functions/sort.h"
#include "functions/vector_math.h"
#include "functions/switch.h"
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
// receives the span inside it. With NEAREST_SPAN_LEAVING, a collider the segment starts inside of counts only
// where the segment enters it again.
Collider* FindFirstColliderOnSegment(s32 flags, Vec4* from, Vec4* to, s32 count, Collider** list, ColliderSpan* out)
{
    f32 nearestTime = F32_MAX;
    Collider* nearest = NULL;
    ColliderSpan spans[2];
    for (s32 i = 0; i < count; i++) {
        Collider* candidate = list[i];
        s32 spanCount = CollectColliderSpans(candidate, from, to, 2, spans);
        s32 chosen = 0;
        if (spanCount > 0 && spans[0].time[0] == 0.0f && (flags & NEAREST_SPAN_LEAVING)) {
            chosen = 1;
        }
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
    const u64 untouchable = COLLIDER_FLAG_BODY_UNTOUCHABLE | COLLIDER_FLAG_PART_UNTOUCHABLE;
    for (s32 i = 0; i < count; i++) {
        Collider* collider = list[i];
        if (collider->colliderFlags & untouchable) {
            continue;
        }
        s32 added = CollectColliderSpans(collider, from, to, max - total, out + total);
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
    if (self->colliderFlags & COLLIDER_FLAG_SPHERE) {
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
    if (self->colliderFlags & COLLIDER_FLAG_SPHERE) {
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
    if (self->colliderFlags & COLLIDER_FLAG_SPHERE) {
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
        Vu0::Q(out->point[i]) = Vu0::MulXSum(Vu0::Q(*to), Vu0::Scalar(time), Vu0::Q(*from), Vu0::Scalar(1.0f - time));
        Vu0::Vec fromCenter = Vu0::Sub(Vu0::Vec::Of(out->point[i]), Vu0::Vec::Of(*center));
        Vu0::Q(out->normal[i]) = fromCenter.q;
        Vu0::Q(out->normal[i]) = Vu0::NormalizeOr(fromCenter, Vu0::Vec::Of(g_unitXVector)).q;
    }
    out->spanKind = SPAN_KIND_SPHERE;
}

// Finds the span of the whole line through from and to inside a sphere, its times as fractions of the segment
// that may lie beyond its ends. Returns 0 for a miss.
//
// Solves |from + t (to - from) - center|^2 = radius^2, A t^2 + B t + C = 0.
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
    f32 quadC = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(fromCenter), Vu0::Q(fromCenter))) - radius * radius;
    f32 halfB = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(motion), Vu0::Q(fromCenter)));
    f32 quadA = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(motion), Vu0::Q(motion)));
    f32 quadB = 2.0f * halfB;
    f32 discriminant = quadB * quadB - quadA * (quadC * 4.0f);
    if (discriminant < 0.0001f) {
        return 0;
    }
    discriminant = Fpu::Sqrt(discriminant);
    f32 twoA = 2.0f * quadA;
    times[0] = (-quadB - discriminant) / twoA;
    times[1] = (-quadB + discriminant) / twoA;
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
    f32 quadC = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(fromCenter), Vu0::Q(fromCenter))) - radius * radius;
    f32 halfB = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(motion), Vu0::Q(fromCenter)));
    f32 quadA = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(motion), Vu0::Q(motion)));
    f32 quadB = 2.0f * halfB;
    f32 discriminant = quadB * quadB - quadA * (quadC * 4.0f);
    if (discriminant < 0.0001f) {
        return 0;
    }
    discriminant = Fpu::Sqrt(discriminant);
    f32 twoA = 2.0f * quadA;
    f32 entryTime = (-quadB - discriminant) / twoA;
    f32 exitTime = (-quadB + discriminant) / twoA;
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
    Vu0::Q(nearest) = Vu0::MulXSum(Vu0::Q(*from), Vu0::Scalar(1.0f - nearestTime), Vu0::Q(*to), Vu0::Scalar(nearestTime));
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*center), Vu0::Q(nearest));
    ClampVectorLength(&offset, &offset, sweepRadius);
    Vu0::Q(movedFrom) = Vu0::Add(Vu0::Q(*from), Vu0::Q(offset));
    Vu0::Q(movedTo) = Vu0::Add(Vu0::Q(*to), Vu0::Q(offset));
    return CollectSphereSpans(center, &movedFrom, &movedTo, radius, max, out);
}

// Returns v at unit length, or fallback when it is too short. copy is the same vector as v.
static inline u128 NormalizeOfCopy(u128 v, u128 copy, u128 fallback)
{
    u128 len = Vu0::Length(copy);
    if (Vu0::ToFloat(len) < 0.0001f) {
        return fallback;
    }
    return Vu0::DivX(v, len);
}

// Exchanges a span's two ends (its times and params).
static inline void SwapSpanEnds(ColliderSpan* span)
{
    f32 swap = span->time[0];
    span->time[0] = span->time[1];
    span->time[1] = swap;
    swap = span->param[0];
    span->param[0] = span->param[1];
    span->param[1] = swap;
}

// Finds the span of the segment c to d (a mesh's edge) inside the capsule around the segment a to b (the
// path of a swept sphere): time along c-d, param along a-b. Returns 0 for a miss.
// Bug: when the two are parallel, closestTime and closestParam are used without being set.
s32 IntersectSegmentWithCapsule(Vec4* a, Vec4* b, Vec4* c, Vec4* d, f32 radius, s32 max, ColliderSpan* out)
{
    Vec4 cd;
    Vec4 ab;
    Vec4 ca;
    Vec4 normal;
    Vec4 cross;
    Vec4 across;
    Vec4 axis;
    f32 closestTime;
    f32 closestParam;
    if (max == 0) {
        return 0;
    }
    // The two lines' common normal and, unless they are parallel, their closest approach:
    // closestTime along c-d, closestParam along a-b, the normal turned to point from c-d toward a.
    Vu0::Q(cd) = Vu0::Sub(Vu0::Q(*d), Vu0::Q(*c));
    Vu0::Q(ab) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    Vu0::Q(ca) = Vu0::Sub(Vu0::Q(*a), Vu0::Q(*c));
    Vu0::Q(normal) = Vu0::Cross(Vu0::Q(cd), Vu0::Q(ab));
    f32 normalSq = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(normal), Vu0::Q(normal)));
    if (!(normalSq < 0.0001f)) {
        Vu0::Q(cross) = Vu0::Cross(Vu0::Q(ca), Vu0::Q(ab));
        closestTime = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(cross), Vu0::Q(normal))) / normalSq;
        Vu0::Q(cross) = Vu0::Cross(Vu0::Q(ca), Vu0::Q(cd));
        f32 side = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(ca), Vu0::Q(normal)));
        closestParam = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(cross), Vu0::Q(normal))) / normalSq;
        if (side < 0.0f) {
            Vu0::Q(normal) = Vu0::MulX(Vu0::Q(normal), Vu0::Scalar(-1.0f));
        }
    }
    Vu0::Set(normal, Vu0::NormalizeOr(Vu0::Q(normal), Vu0::Q(g_unitZVector)));
    // Lines further apart than the radius miss.
    f32 gap = Vu0::ToFloat(Vu0::Dot(Vu0::Q(ca), Vu0::Q(normal)));
    if (radius < gap) {
        return 0;
    }
    // The unit direction square to both the normal and a-b.
    u128 side = Vu0::Cross(Vu0::Q(normal), Vu0::Q(ab));
    u128 sideCopy = Vu0::Copy(side);
    Vu0::Q(across) = sideCopy;
    Vu0::Set(across, NormalizeOfCopy(side, sideCopy, Vu0::Q(g_unitYVector)));
    // How far either side of the closest approach c-d stays inside the cylinder, as times along c-d
    // and params along a-b.
    f32 halfSpan = Fpu::Sqrt(radius * radius - gap * gap) / Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(cd), Vu0::Q(across)));
    f32 cdDotAb = Vu0::ToFloat(Vu0::Dot(Vu0::Q(cd), Vu0::Q(ab)));
    f32 abDotAb = Vu0::ToFloat(Vu0::Dot(Vu0::Q(ab), Vu0::Q(ab)));
    out->time[0] = closestTime - halfSpan;
    out->time[1] = closestTime + halfSpan;
    halfSpan *= cdDotAb;
    halfSpan /= abDotAb;
    out->param[0] = closestParam - halfSpan;
    out->param[1] = closestParam + halfSpan;
    // Cut the span to the capsule's own segment a-b (param 0 to 1).
    if (out->param[1] < out->param[0]) {
        SwapSpanEnds(out);
    }
    if (out->param[1] < 0.0f) {
        return 0;
    }
    if (out->param[0] > 1.0f) {
        return 0;
    }
    if (out->param[1] - out->param[0] > 0.0001f) {
        f32 f = out->param[0] / (out->param[0] - out->param[1]);
        if (f > 0.0f && f < 1.0f) {
            out->param[0] = (1.0f - f) * out->param[0] + f * out->param[1];
            out->time[0] = (1.0f - f) * out->time[0] + f * out->time[1];
        }
        f = (out->param[0] - 1.0f) / (out->param[0] - out->param[1]);
        if (f > 0.0f && f < 1.0f) {
            out->param[1] = (1.0f - f) * out->param[0] + f * out->param[1];
            out->time[1] = (1.0f - f) * out->time[0] + f * out->time[1];
        }
    }
    // Then to the edge c-d (time 0 to 1).
    if (out->time[0] > out->time[1]) {
        SwapSpanEnds(out);
    }
    if (out->time[1] < 0.0f) {
        return 0;
    }
    if (out->time[0] > 1.0f) {
        return 0;
    }
    if (out->time[1] - out->time[0] > 0.0001f) {
        f32 f = out->time[0] / (out->time[0] - out->time[1]);
        if (f > 0.0f && f < 1.0f) {
            out->time[0] = (1.0f - f) * out->time[0] + f * out->time[1];
            out->param[0] = (1.0f - f) * out->param[0] + f * out->param[1];
        }
        f = (out->time[0] - 1.0f) / (out->time[0] - out->time[1]);
        if (f > 0.0f && f < 1.0f) {
            out->time[1] = (1.0f - f) * out->time[0] + f * out->time[1];
            out->param[1] = (1.0f - f) * out->param[0] + f * out->param[1];
        }
    }
    // The points and their normals: along the axis at the capsule's ends, else square to it.
    // Bug: the point where it leaves is tested with the param of the one where it enters.
    axis = ab;
    Vu0::Set(axis, Vu0::NormalizeOr(Vu0::Q(axis), Vu0::Q(g_unitXVector)));
    for (s32 i = 0; i < 2; i++) {
        f32 endTime = out->time[i];
        Vu0::Q(out->point[i]) = Vu0::MulXSum(Vu0::Vec::Of(*c), Vu0::Vec::Scalar(1.0f - endTime), Vu0::Vec::Of(*d),
                                             Vu0::Vec::Scalar(endTime)).q;
        if (out->param[0] == 0.0f) {
            Vu0::Q(out->normal[i]) = Vu0::MulX(Vu0::Vec::Of(axis), Vu0::Vec::Scalar(-1.0f)).q;
        } else if (out->param[0] == 1.0f) {
            out->normal[i] = axis;
        } else {
            Vu0::Q(ca) = Vu0::Sub(Vu0::Vec::Of(out->point[i]), Vu0::Vec::Of(*a)).q;
            SplitVectorAlongAxis(&ca, &axis, NULL, &out->normal[i]);
            Vu0::Q(out->normal[i]) = Vu0::NormalizeOr(Vu0::Vec::Of(out->normal[i]), Vu0::Vec::Of(g_unitZVector)).q;
        }
    }
    out->spanKind = SPAN_KIND_CAPSULE;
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
    s32 j;

    PushBackMemoryMark();
    SpanEnd* ends = (SpanEnd*)AllocateBackMemory(count * 2 * sizeof(SpanEnd));
    SpanEnd* end = ends;
    for (s32 i = 0; i < count; i++) {
        for (j = 0; j < 2; j++) {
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
    end = ends;
    s32 openCount = 0;
    while (end < lastEnd) {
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
        end++;
    }

    PopBackMemoryMark();
    return merged - spans;
}

// Collects the spans of a segment swept with radius inside a mesh, at most max: those of the segment itself,
// merged with where the mesh's edges cross the capsule around it. Returns their number.
s32 CollectSweptTreeSpans(MeshTree* tree, CollisionMesh* mesh, Vec4* from, Vec4* to, s32 max, ColliderSpan* out, f32 radius)
{
    Vec4 mid;
    s32 total;
    s32 reachedCount;
    s32 i;
    if (max == 0) {
        return 0;
    }
    PushBackMemoryMark();
    // Cut the tree at a sphere that holds the whole sweep.
    Vu0::Q(mid) = Vu0::MulXSum(Vu0::Q(*from), Vu0::Scalar(0.5f), Vu0::Q(*to), Vu0::Scalar(0.5f));
    f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(*from), Vu0::Q(*to))));
    FaceTreeNode* reachedEnd = (FaceTreeNode*)AllocateBackMemory(tree->cutNodeCapacity * sizeof(FaceTreeNode));
    FaceTreeNode* reached = reachedEnd;
    s32 side = ClassifySphereInFaceTree(tree->nodes, &mid, len * 0.5f + radius, &reachedEnd);
    switch (side) {
    case FACE_TREE_OUTSIDE:
        total = 0;
        break;
    case FACE_TREE_INSIDE:
        FillMemory(out, 0, sizeof(ColliderSpan));
        total = 1;
        out->point[0] = *from;
        out->point[1] = *to;
        out->time[1] = 1.0f;
        break;
    case FACE_TREE_CUT:
    default:
        reachedCount = reachedEnd - reached;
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
                ColliderSpan* edgeSpans = out + total;
                s32 added = IntersectSegmentWithCapsule(from, to, &mesh->verts[edge->v[0]], &mesh->verts[edge->v[1]],
                                                        radius, max - total, edgeSpans);
                if (added > 0) {
                    // Their times are along the edge: take the params along the segment instead.
                    ColliderSpan* span = edgeSpans;
                    ColliderSpan* edgeSpansEnd = span + added;
                    for (; span < edgeSpansEnd; span++) {
                        f32 entry = span->param[0];
                        f32 exit = span->param[1];
                        span->time[0] = entry;
                        span->time[1] = exit;
                        if (exit < entry) {
                            span->time[0] = exit;
                            span->time[1] = entry;
                        }
                    }
                    total = MergeOverlappingSpans(total + added, out);
                }
            }
        }
        for (i = 0; i < reachedCount; i++) {
            reached[i].face->flags &= (u16)~(MESH_FACE_SWEEP_REACHED | MESH_FACE_SWEEP_EDGES_TESTED);
        }
        break;
    }
    PopBackMemoryMark();
    return total;
}

// Unused.
extern const f32 g_unusedSpanLimit = F32_MAX;
