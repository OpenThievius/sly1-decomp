// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "vu0.h"
#include "collider.h"
#include "shapes.h"
#include "fpu.h"
#include "globals.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/heap.h"
#include "functions/warp_menu.h"
#include "functions/zone_collider.h"

// A span's endpoint as MergeOverlappingSpans sorts them.
struct SpanEvent {
    f32 time;
    s32 end;
    u8 pad0[8];
    Quad16 point;
    Quad16 normal;
};

// The collision tree TestTreeSegmentHit walks: its records, objects and their edge links, the
// other objects, the vertex set and the query.
struct SpanRecord {
    struct SpanObject* obj;
    u8 pad04[8];
};
struct SpanLink {
    s16 vertA;
    s16 vertB;
    u8 pad04[2];
    s16 other;
    SpanLink* next;
};
struct SpanObject {
    u8 pad00[0x14];
    SpanLink* links;
    u8 pad18[4];
    u16 flags;
};
struct SpanOther {
    u8 pad00[0x1C];
    u16 flags;
    u8 pad1E[2];
};
struct SpanSet {
    u8 pad00[8];
    u8* verts;
    u8 padC[4];
    SpanOther* others;
};
struct SpanQuery {
    u8 pad00[4];
    s32 count;
    void* tree;
};

// ColliderSpan::spanKind as this file's tests write it (the tree's own face spans are kind 0).
enum SpanKind {
    SPAN_KIND_SPHERE = 1,  // through a bounding sphere (CollectBoundsSpans, FindSegmentSphereSpan)
    SPAN_KIND_CAPSULE = 2, // through the capsule around an edge (IntersectSegmentWithCapsule)
    SPAN_KIND_MERGED = 4,  // overlapping spans joined into one (MergeOverlappingSpans)
};

// SpanObject::flags and SpanOther::flags marks TestTreeSegmentHit sets for the length of a test.
#define SPAN_OBJECT_REACHED 0x100      // the face is among those the query reached
#define SPAN_OBJECT_EDGES_TESTED 0x200 // its edges' capsules have been tested

// FindNearestSpanObject's flags.
#define NEAREST_SPAN_LEAVING 1 // a segment that starts inside a collider counts where it leaves

extern "C" void* FillMemory(void* p, s32 value, s32 size);
void SortElements(void* base, u32 n, u32 size, s32 (*compare)(const void* x, const void* y));

// Finds which of the colliders in list the segment between from and to meets first and gives it,
// with the span in *out when out is given; null when none. With NEAREST_SPAN_LEAVING a segment
// that starts inside a collider counts its second span (where it leaves).
Collider* FindNearestSpanObject(s32 flags, Vec4* from, Vec4* to, s32 count, Collider** list, ColliderSpan* out)
{
    f32 nearestTime = 3.4028235e+38f; // FLT_MAX
    Collider* nearest = 0;
    ColliderSpan spans[2];
    for (s32 i = 0; i < count; i++) {
        Collider* candidate = list[i];
        s32 spanCount = CollectColliderSpans(candidate, from, to, 2, spans);
        // The span that counts: the first, or the second when the segment starts inside.
        s32 chosen = 0;
        if (spanCount > 0 && spans[0].time[0] == 0.0f) {
            if (flags & NEAREST_SPAN_LEAVING) chosen = 1;
        }
        if (chosen < spanCount && spans[chosen].time[0] < nearestTime) {
            nearestTime = spans[chosen].time[0];
            nearest = candidate;
            if (out != 0) {
                *out = spans[chosen];
            }
        }
    }
    return nearest;
}

// Collects the spans of the segment between from and to against every collider of the list that
// takes part in queries (neither COLLIDER_FLAG_BODY_UNTOUCHABLE nor COLLIDER_FLAG_PART_UNTOUCHABLE),
// merging the overlapping ones, at most max in all, into out. Gives how many there are.
s32 CollectSpansFromList(void* from, void* to, s32 count, Collider** list, s32 max, ColliderSpan* out)
{
    s32 total = 0;
    const u64 untouchable = COLLIDER_FLAG_BODY_UNTOUCHABLE | COLLIDER_FLAG_PART_UNTOUCHABLE;
    for (s32 i = 0; i < count; i++) {
        Collider* collider = list[i];
        if ((collider->colliderFlags & untouchable) == 0) {
            s32 added = CollectColliderSpans(collider, (Vec4*)from, (Vec4*)to, max - total, out + total);
            if (added != 0) {
                if (total != 0) {
                    added = MergeOverlappingSpans(total + added, out);
                }
                total = added;
            }
        }
    }
    return total;
}

// Collects the spans along the segment between from and to through the collider's own tree (up to
// max into out), or through its bounding sphere when it has no tree and is a sphere
// (COLLIDER_FLAG_SPHERE); gives back the count, 0 if neither.
s32 CollectColliderSpans(Collider* self, Vec4* from, Vec4* to, s32 max, ColliderSpan* out)
{
    if (self->tree.nodes != 0) {
        return CollectTreeNodeSpans((FaceTreeNode*)self->tree.nodes, (Vec4*)from, (Vec4*)to, 0, max, (ColliderSpan*)out);
    }
    if (self->colliderFlags & COLLIDER_FLAG_SPHERE) {
        return CollectBoundsSpans(&self->worldPos, from, to, self->sphereRadius, max, out);
    }
    return 0;
}

// Like CollectColliderSpans but for a given tree node instead of the collider's own tree:
// collects the spans the segment between from and to covers into out (up to max), or tests the
// bounding sphere when node is null; 0 if the collider is no sphere either.
s32 CollectColliderSpansInTree(Collider* self, void* node, void* from, void* to, s32 max, ColliderSpan* out)
{
    if (node != 0) {
        return CollectTreeNodeSpans((FaceTreeNode*)node, (Vec4*)from, (Vec4*)to, 0, max, (ColliderSpan*)out);
    }
    if (self->colliderFlags & COLLIDER_FLAG_SPHERE) {
        return CollectBoundsSpans(&self->worldPos, (Vec4*)from, (Vec4*)to, self->sphereRadius, max, out);
    }
    return 0;
}

// Tests the segment between from and to (swept with radius) against the collider's tree if it has
// one, or else its bounding sphere when it is a sphere (COLLIDER_FLAG_SPHERE), and gives back how
// many hits it wrote to out (up to max); 0 when it has neither.
s32 TestColliderSegmentHit(Collider* self, void* from, void* to, f32 radius, s32 max, ColliderSpan* out)
{
    if (self->tree.nodes != 0) {
        return TestTreeSegmentHit((SpanQuery*)&self->tree, (SpanSet*)&self->meshCopy, (Vec4*)from, (Vec4*)to, max, out, radius);
    }
    if (self->colliderFlags & COLLIDER_FLAG_SPHERE) {
        return TestBoundsSegmentHit((u8*)&self->worldPos, from, to, max, out, self->sphereRadius, radius);
    }
    return 0;
}

// Writes a sphere span's two ends at the given times along a-b into out: each end's point on the
// segment and its outward normal from center (the x axis when the point is at the centre).
static inline void WriteSphereSpan(Vec4* center, Vec4* a, Vec4* b, f32* roots, ColliderSpan* out)
{
    for (s32 j = 0; j < 2; j++) {
        f32 t = roots[j];
        out->time[j] = t;
        Vu0::Q(out->q[j]) = Vu0::MulXSum(Vu0::Q(*b), Vu0::Scalar(t), Vu0::Q(*a), Vu0::Scalar(1.0f - t));
        Vu0::Vec d = Vu0::Sub(Vu0::Vec::Of(out->q[j]), Vu0::Vec::Of(*center));
        *(Vu0::Vec*)&out->q[j + 2] = d;
        *(Vu0::Vec*)&out->q[j + 2] = Vu0::NormalizeOr(d, Vu0::Vec::Of(g_unitXVector));
    }
    out->spanKind = SPAN_KIND_SPHERE;
}

// The span where the line through a and b is inside the sphere of the given radius around center
// (the roots of a quadratic in the time along the segment, not cut to the segment): the points,
// their directions from center and the times, into out. Gives 1, or 0 for a miss.
s32 FindSegmentSphereSpan(Vec4* center, Vec4* a, Vec4* b, f32 radius, s32 count, ColliderSpan* out)
{
    if (count <= 0) {
        return 0;
    }
    Vec4 ab;
    Vec4 pa;
    f32 roots[2];
    // Solve |a + t (b - a) - center| = radius for t: A t^2 + B t + C = 0 with A = ab.ab,
    // B = 2 ab.pa, C = pa.pa - radius^2; a tangent or a miss gives no span.
    Vu0::Q(ab) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    Vu0::Q(pa) = Vu0::Sub(Vu0::Q(*a), Vu0::Q(*center));
    f32 quadC = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(pa), Vu0::Q(pa))) - radius * radius;
    f32 halfB = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(ab), Vu0::Q(pa)));
    f32 quadA = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(ab), Vu0::Q(ab)));
    f32 quadB = halfB + halfB;
    f32 disc = quadB * quadB - quadA * (quadC * 4.0f);
    if (disc < 0.0001f) {
        return 0;
    }
    disc = Fpu::Sqrt(disc);
    f32 twoA = quadA + quadA;
    roots[0] = (-quadB - disc) / twoA;
    roots[1] = (-quadB + disc) / twoA;
    // Each root: its point on the line and its direction out from p.
    WriteSphereSpan(center, a, b, roots, out);
    return 1;
}

// Clamps of a root to the segment, written with GCC's >? and <? so that max.s and min.s take the
// constant and the root in retail's operand order.
static inline f32 MaxF(f32 a, f32 b) { return a >? b; }
static inline f32 MinF(f32 a, f32 b) { return b <? a; }
// Intersects the segment a to b with the sphere of the given radius at center: solves the quadratic for
// the two times the line meets the sphere, clips them to the segment (0 to 1) and gives one span
// (SPAN_KIND_SPHERE) with the entry and exit points and the outward normals, or 0 for a miss.
s32 CollectBoundsSpans(Vec4* center, Vec4* a, Vec4* b, f32 radius, s32 count, ColliderSpan* out)
{
    if (count <= 0) {
        return 0;
    }
    Vec4 ab;
    Vec4 pa;
    f32 roots[2];
    // Solve |a + t (b - a) - center| = radius for t: A t^2 + B t + C = 0 with A = ab.ab,
    // B = 2 ab.pa, C = pa.pa - radius^2; a tangent or a miss gives no span.
    Vu0::Q(ab) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    Vu0::Q(pa) = Vu0::Sub(Vu0::Q(*a), Vu0::Q(*center));
    f32 quadC = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(pa), Vu0::Q(pa))) - radius * radius;
    f32 halfB = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(ab), Vu0::Q(pa)));
    f32 quadA = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(ab), Vu0::Q(ab)));
    f32 quadB = halfB + halfB;
    f32 disc = quadB * quadB - quadA * (quadC * 4.0f);
    if (disc < 0.0001f) {
        return 0;
    }
    disc = Fpu::Sqrt(disc);
    f32 twoA = quadA + quadA;
    f32 firstRoot = (-quadB - disc) / twoA;
    f32 secondRoot = (-quadB + disc) / twoA;
    roots[0] = firstRoot;
    roots[1] = secondRoot;
    // A sphere wholly before or after the segment is missed; otherwise the times are cut to the
    // segment.
    if (firstRoot < 0.0f && secondRoot < 0.0f) {
        return 0;
    }
    if (1.0f < firstRoot && 1.0f < secondRoot) {
        return 0;
    }
    roots[0] = MaxF(0.0f, roots[0]);
    roots[1] = MinF(roots[1], 1.0f);
    WriteSphereSpan(center, a, b, roots, out);
    return 1;
}

// Whether the segment from-to, moved toward the sphere around center by the offset from its
// nearest point to center (at most reach long), hits it (CollectBoundsSpans): a segment swept
// with radius reach against the sphere.
s32 TestBoundsSegmentHit(void* center, void* from, void* to, s32 max, ColliderSpan* out, f32 radius, f32 reach)
{
    Vec4 nearest;
    Vec4 offset;
    Vec4 movedFrom;
    Vec4 movedTo;
    f32 nearestTime;
    f32 distance;
    MeasurePointToSegment((Vec4*)center, (Vec4*)from, (Vec4*)to, &nearestTime, &distance);
    Vu0::Q(nearest) = Vu0::MulXSum(Vu0::Q(*(Vec4*)from), Vu0::Scalar(1.0f - nearestTime), Vu0::Q(*(Vec4*)to), Vu0::Scalar(nearestTime));
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*(Vec4*)center), Vu0::Q(nearest));
    ClampVectorLength(&offset, &offset, reach);
    Vu0::Q(movedFrom) = Vu0::Add(Vu0::Q(*(Vec4*)from), Vu0::Q(offset));
    Vu0::Q(movedTo) = Vu0::Add(Vu0::Q(*(Vec4*)to), Vu0::Q(offset));
    return CollectBoundsSpans((Vec4*)center, &movedFrom, &movedTo, radius, max, out);
}

// v divided by the length of its copy vc, or the fallback when that is near zero.
static inline u128 NormalizeOfCopy(u128 v, u128 vc, u128 fallback)
{
    u128 len = Vu0::Length(vc);
    if (Vu0::ToFloatMoved(len) < 0.0001f) {
        return fallback;
    }
    return Vu0::DivX(v, len);
}

// Intersects the segment c to d (a collision edge) with the capsule of radius around the segment
// a to b (the path of a swept sphere). Finds the closest approach of the two lines, the span of
// c-d inside the capsule (time along c-d, param along a-b) clipped to both segments, and the entry
// and exit points on c-d with the capsule's surface normals there. Gives 1 and writes one span
// into out (SPAN_KIND_CAPSULE), or 0 for a miss. TestTreeSegmentHit runs it for each tree edge.
s32 IntersectSegmentWithCapsule(Vec4* a, Vec4* b, Vec4* c, Vec4* d, f32 radius, s32 count, ColliderSpan* out)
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
    if (count == 0)
        return 0;
    // The two lines' common normal and, unless they are parallel, their closest approach:
    // closestTime along c-d, closestParam along a-b, the normal turned to point from c-d toward a.
    Vu0::Q(cd) = Vu0::Sub(Vu0::Q(*d), Vu0::Q(*c));
    Vu0::Q(ab) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    Vu0::Q(ca) = Vu0::Sub(Vu0::Q(*a), Vu0::Q(*c));
    Vu0::Q(normal) = Vu0::Cross(Vu0::Q(cd), Vu0::Q(ab));
    f32 normalSq = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(normal), Vu0::Q(normal)));
    if (!(normalSq < 0.0001f)) {
        Vu0::Q(cross) = Vu0::Cross(Vu0::Q(ca), Vu0::Q(ab));
        closestTime = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(cross), Vu0::Q(normal))) / normalSq;
        Vu0::Q(cross) = Vu0::Cross(Vu0::Q(ca), Vu0::Q(cd));
        f32 side = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(ca), Vu0::Q(normal)));
        closestParam = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(cross), Vu0::Q(normal))) / normalSq;
        if (side < 0.0f)
            Vu0::Q(normal) = Vu0::MulX(Vu0::Q(normal), Vu0::Scalar(-1.0f));
    }
    Vu0::Set(normal, Vu0::NormalizeOr(Vu0::Q(normal), Vu0::Q(g_unitZVector)));
    // Lines further apart than the radius miss.
    f32 gap = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(ca), Vu0::Q(normal)));
    if (radius < gap)
        return 0;
    // The unit direction square to both the normal and a-b.
    {
        u128 side = Vu0::Cross(Vu0::Q(normal), Vu0::Q(ab));
        u128 sideCopy = Vu0::Copy(side);
        Vu0::Q(across) = sideCopy;
        Vu0::Set(across, NormalizeOfCopy(side, sideCopy, Vu0::Q(g_unitYVector)));
    }
    // How far either side of the closest approach c-d stays inside the cylinder, as times along c-d
    // and params along a-b.
    f32 halfSpan = Fpu::Sqrt(radius * radius - gap * gap) / Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(cd), Vu0::Q(across)));
    f32 cdDotAb = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(cd), Vu0::Q(ab)));
    f32 abDotAb = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(ab), Vu0::Q(ab)));
    out->time[0] = closestTime - halfSpan;
    out->time[1] = closestTime + halfSpan;
    halfSpan = halfSpan * cdDotAb;
    halfSpan = halfSpan / abDotAb;
    out->param[0] = closestParam - halfSpan;
    out->param[1] = closestParam + halfSpan;
    // Cut the span to the capsule's own segment a-b (param 0 to 1).
    if (out->param[1] < out->param[0]) {
        f32 swap = out->time[0];
        out->time[0] = out->time[1];
        out->time[1] = swap;
        swap = out->param[0];
        out->param[0] = out->param[1];
        out->param[1] = swap;
    }
    if (out->param[1] < 0.0f)
        return 0;
    if (1.0f < out->param[0])
        return 0;
    // (A CutSpanToUnit(cut, follow) helper for this block and the one below adds 24 bytes.)
    if (0.0001f < out->param[1] - out->param[0]) {
        f32 f = out->param[0] / (out->param[0] - out->param[1]);
        if (0.0f < f && f < 1.0f) {
            out->param[0] = (1.0f - f) * out->param[0] + f * out->param[1];
            out->time[0] = (1.0f - f) * out->time[0] + f * out->time[1];
        }
        f = (out->param[0] - 1.0f) / (out->param[0] - out->param[1]);
        if (0.0f < f && f < 1.0f) {
            out->param[1] = (1.0f - f) * out->param[0] + f * out->param[1];
            out->time[1] = (1.0f - f) * out->time[0] + f * out->time[1];
        }
    }
    // Then to the edge c-d (time 0 to 1).
    if (out->time[0] > out->time[1]) {
        f32 swap = out->time[0];
        out->time[0] = out->time[1];
        out->time[1] = swap;
        swap = out->param[0];
        out->param[0] = out->param[1];
        out->param[1] = swap;
    }
    if (out->time[1] < 0.0f)
        return 0;
    if (1.0f < out->time[0])
        return 0;
    if (0.0001f < out->time[1] - out->time[0]) {
        f32 f = out->time[0] / (out->time[0] - out->time[1]);
        if (0.0f < f && f < 1.0f) {
            out->time[0] = (1.0f - f) * out->time[0] + f * out->time[1];
            out->param[0] = (1.0f - f) * out->param[0] + f * out->param[1];
        }
        f = (out->time[0] - 1.0f) / (out->time[0] - out->time[1]);
        if (0.0f < f && f < 1.0f) {
            out->time[1] = (1.0f - f) * out->time[0] + f * out->time[1];
            out->param[1] = (1.0f - f) * out->param[0] + f * out->param[1];
        }
    }
    // The points and their normals: along the axis at the capsule's ends, else square to it.
    Vu0::Q(axis) = Vu0::Q(ab);
    Vu0::Set(axis, Vu0::NormalizeOr(Vu0::Q(axis), Vu0::Q(g_unitXVector)));
    for (s32 i = 0; i < 2; i++) {
        f32 endTime = out->time[i];
        Vu0::Q(out->q[i]) = Vu0::MulXSum(Vu0::Vec::Of(*c), Vu0::Vec::Scalar(1.0f - endTime), Vu0::Vec::Of(*d), Vu0::Vec::Scalar(endTime)).q;
        if (out->param[0] == 0.0f) {
            Vu0::Q(out->q[i + 2]) = Vu0::MulX(Vu0::Vec::Of(axis), Vu0::Vec::Scalar(-1.0f)).q;
        } else if (out->param[0] == 1.0f) {
            *(Vec4*)&out->q[i + 2] = axis;
        } else {
            Vu0::Q(ca) = Vu0::Sub(Vu0::Vec::Of(out->q[i]), Vu0::Vec::Of(*a)).q;
            SplitVectorAlongAxis(&ca, &axis, 0, (Vec4*)&out->q[i + 2]);
            Vu0::Q(out->q[i + 2]) = Vu0::NormalizeOr(Vu0::Vec::Of(out->q[i + 2]), Vu0::Vec::Of(g_unitZVector)).q;
        }
    }
    out->spanKind = SPAN_KIND_CAPSULE;
    return 1;
}

LINKER_REMNANT(func_00142990);

// Sort comparison for span events: orders by time, treating times within 0.0001 as equal, then by
// the end flag.
s32 CompareSpanEndpoints(SpanEvent* a, SpanEvent* b)
{
    f32 d = a->time - b->time;
    if (d < -0.0001f)
        return -1;
    if (0.0001f < d)
        return 1;
    return a->end - b->end;
}

// Merges overlapping spans of the array in place: sorts the endpoints of all spans by time and
// keeps one span for each run in which some span is open (each takes the first start's and the last
// end's time, point and normal, SPAN_KIND_MERGED). Gives the number left.
s32 MergeOverlappingSpans(s32 count, ColliderSpan* spans)
{
    SpanEvent* events;
    SpanEvent* event;
    SpanEvent* eventsEnd;
    ColliderSpan* merged;
    s32 i;
    s32 j;
    s32 openCount;

    // Every span's start and end as an event.
    PushBackMemoryMark();
    events = (SpanEvent*)AllocateBackMemory(count * 2 * sizeof(SpanEvent));
    event = events;
    for (i = 0; i < count; i++) {
        for (j = 0; j < 2; j++) {
            event->end = j;
            event->time = spans[i].time[j];
            event->point = spans[i].q[j];
            event->normal = spans[i].q[j + 2];
            event++;
        }
    }

    SortElements(events, count * 2, sizeof(SpanEvent), (s32 (*)(const void*, const void*))CompareSpanEndpoints);

    // Sweep the events in time order: a merged span opens with the first span to open and closes
    // with the last to close.
    merged = spans;
    eventsEnd = event;
    event = events;
    openCount = 0;
    while (event < eventsEnd) {
        if (event->end == 0) {
            openCount++;
            if (openCount == 1) {
                merged->time[0] = event->time;
                merged->q[0] = event->point;
                merged->q[2] = event->normal;
                merged->spanKind = SPAN_KIND_MERGED;
            }
        } else {
            openCount--;
            if (openCount == 0) {
                merged->time[1] = event->time;
                merged->q[1] = event->point;
                merged->q[3] = event->normal;
                merged++;
            }
        }
        event++;
    }

    PopBackMemoryMark();
    return merged - spans;
}

// Collects the spans where the segment from-to, swept with radius, hits a collision tree: with the
// swept segment wholly inside the tree it is one span; otherwise the tree's face spans plus, for
// each edge between two faces the query reached, where that edge crosses the capsule around the
// segment (IntersectSegmentWithCapsule), merged (MergeOverlappingSpans). Gives how many were
// written, at most max. TestColliderSegmentHit calls it for a collider with a tree.
s32 TestTreeSegmentHit(SpanQuery* query, SpanSet* set, Vec4* from, Vec4* to, s32 max, ColliderSpan* out, f32 radius)
{
    Vec4 mid;
    SpanRecord* reachedEnd;
    SpanRecord* reached;
    s32 total;
    s32 reachedCount;
    s32 i;
    if (max == 0) {
        return 0;
    }
    PushBackMemoryMark();
    // Ask the tree about the sphere around the segment's middle that holds the whole segment and
    // the radius; the faces it reaches are appended to reached.
    f32 h = 0.5f;
    u128 half = Vu0::Scalar(h);
    Vu0::Q(mid) = Vu0::MulXSum(Vu0::Q(*from), half, Vu0::Q(*to), half);
    f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(*from), Vu0::Q(*to))));
    reachedEnd = (SpanRecord*)AllocateBackMemory(query->count * sizeof(SpanRecord));
    reached = reachedEnd;
    f32 halfLen = len * h;
    s32 answer = QueryPlaneTreePoint((PlaneTreeNode*)query->tree, &mid, halfLen + radius, (PlaneTreeOutput*)&reachedEnd);
    // The answers are zone_collider.cpp's PlaneTreeAnswer.
    switch (answer) {
    // Wholly outside (PLANE_TREE_ABOVE): no span.
    case 1:
        total = 0;
        break;
    // Wholly inside (PLANE_TREE_BELOW): one span over the whole segment.
    case 0:
        FillMemory(out, 0, sizeof(ColliderSpan));
        total = 1;
        *(Vec4*)&out->q[0] = *from;
        *(Vec4*)&out->q[1] = *to;
        out->time[1] = 1.0f;
        break;
    // Crossing (PLANE_TREE_CUT): the spans of the tree's faces it reached, then those of the
    // capsules around the edges between two reached faces (each face's edges once), merged as
    // they come.
    case 2:
    default:
        reachedCount = reachedEnd - reached;
        total = CollectTreeNodeSpans((FaceTreeNode*)((void*)(reachedEnd - 1)), from, to, 0, max, out);
        for (i = 0; i < reachedCount; i++) {
            reached[i].obj->flags |= SPAN_OBJECT_REACHED;
        }
        for (i = 0; i < reachedCount; i++) {
            SpanObject* face = reached[i].obj;
            if ((face->flags & SPAN_OBJECT_EDGES_TESTED) == 0) {
                face->flags |= SPAN_OBJECT_EDGES_TESTED;
                for (SpanLink* edge = face->links; edge != 0; edge = edge->next) {
                    SpanOther* neighbour = &set->others[edge->other];
                    if ((neighbour->flags & SPAN_OBJECT_REACHED) != 0) {
                        ColliderSpan* edgeSpans = out + total;
                        s32 got = IntersectSegmentWithCapsule(from, to, (Vec4*)(set->verts + edge->vertA * 16), (Vec4*)(set->verts + edge->vertB * 16), radius, max - total, edgeSpans);
                        if (got > 0) {
                            // Give the edge spans their times along from-to (their param), in order.
                            ColliderSpan* span = edgeSpans;
                            ColliderSpan* edgeSpansEnd = span + got;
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
                            total = MergeOverlappingSpans(total + got, out);
                        }
                    }
                }
            }
        }
        // Clear both marks again.
        for (i = 0; i < reachedCount; i++) {
            reached[i].obj->flags &= (u16)~(SPAN_OBJECT_REACHED | SPAN_OBJECT_EDGES_TESTED);
        }
        break;
    }
    PopBackMemoryMark();
    return total;
}

LINKER_REMNANT(func_00142EC8);

// The file's .rodata ends with a second FLT_MAX that no code loads: the constant of a function
// the linker stripped (one of the two above), kept here as the value it is.
extern const f32 D_00249E48 = 3.4028235e+38f;
