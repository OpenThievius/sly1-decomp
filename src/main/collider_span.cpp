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

extern "C" void* FillMemory(void* p, s32 value, s32 size);
void SortElements(void* base, u32 n, u32 size, s32 (*compare)(const void* x, const void* y));

// Finds which of the colliders in list the segment between from and to meets first and gives it, with the span
// in *out when out is given; null when none. With flags bit 0 a segment that starts inside an
// object counts its second span (where it leaves).
Collider* FindNearestSpanObject(s32 flags, Vec4* from, Vec4* to, s32 count, Collider** list, ColliderSpan* out)
{
    f32 bestKey = 3.4028235e+38f;
    Collider* best = 0;
    ColliderSpan buf[2];
    for (s32 i = 0; i < count; i++) {
        Collider* candidate = list[i];
        s32 n = CollectColliderSpans(candidate, from, to, 2, buf);
        s32 idx = 0;
        if (n > 0 && buf[0].time[0] == 0.0f) {
            if (flags & 1) idx = 1;
        }
        if (idx < n && buf[idx].time[0] < bestKey) {
            bestKey = buf[idx].time[0];
            best = candidate;
            if (out != 0) {
                *out = buf[idx];
            }
        }
    }
    return best;
}

// Collects the spans of the segment between from and to against every collider of the list that is not flagged
// to be skipped (colliderFlags bits 42 and 43), merging the overlapping ones, at most max in all, into
// out. Gives how many there are.
s32 CollectSpansFromList(void* from, void* to, s32 count, Collider** list, s32 max, ColliderSpan* out)
{
    s32 result = 0;
    if (count > 0) {
        const u64 mask = 0xC000ULL << 28;
        Collider** p = list;
        s32 n = count;
        do {
            Collider* e = *p;
            if ((e->colliderFlags & mask) == 0) {
                s32 r = CollectColliderSpans(e, (Vec4*)from, (Vec4*)to, max - result, out + result);
                if (r != 0) {
                    if (result != 0) {
                        r = MergeOverlappingSpans(result + r, out);
                    }
                    result = r;
                }
            }
            n--;
            p++;
        } while (n != 0);
    }
    return result;
}

// Collects the spans along the segment between from and to through the collider's own tree (up to max into
// out), or through its bounding shape when it has no tree and flag 0x8000<<25 is set; gives back
// the count, 0 if neither.
s32 CollectColliderSpans(Collider* self, Vec4* from, Vec4* to, s32 max, ColliderSpan* out)
{
    if (self->tree.nodes != 0) {
        return CollectTreeNodeSpans((FaceTreeNode*)self->tree.nodes, (Vec4*)from, (Vec4*)to, 0, max, (ColliderSpan*)out);
    }
    if (self->colliderFlags & ((u64)0x8000 << 25)) {
        return CollectBoundsSpans(&self->worldPos, from, to, self->sphereRadius, max, out);
    }
    return 0;
}

// Like CollectColliderSpans but for a given tree node instead of the collider's own tree:
// collects the spans the segment between from and to covers into out (up to max), or tests the bounding shape
// when node is null; 0 if there is no shape either.
s32 CollectColliderSpansInTree(Collider* self, void* node, void* from, void* to, s32 max, ColliderSpan* out)
{
    if (node != 0) {
        return CollectTreeNodeSpans((FaceTreeNode*)node, (Vec4*)from, (Vec4*)to, 0, max, (ColliderSpan*)out);
    }
    if (self->colliderFlags & ((u64)0x8000 << 25)) {
        return CollectBoundsSpans(&self->worldPos, (Vec4*)from, (Vec4*)to, self->sphereRadius, max, out);
    }
    return 0;
}

// Tests the segment between from and to (swept with radius) against the collider's tree if it has one, or
// else its bounding shape when flag 0x8000<<25 is set, and gives back how many hits it wrote to
// out (up to max); 0 when it has neither.
s32 TestColliderSegmentHit(Collider* self, void* from, void* to, f32 radius, s32 max, ColliderSpan* out)
{
    if (self->tree.nodes != 0) {
        return TestTreeSegmentHit((SpanQuery*)&self->tree, (SpanSet*)&self->meshCopy, (Vec4*)from, (Vec4*)to, max, out, radius);
    }
    if (self->colliderFlags & ((u64)0x8000 << 25)) {
        return TestBoundsSegmentHit((u8*)&self->worldPos, from, to, max, out, self->sphereRadius, radius);
    }
    return 0;
}

// The spans where the segment a-b is inside the sphere of the given radius around p (the roots
// of a quadratic in the position along the segment): the points, their directions from p and
// the times, into out.
s32 FindSegmentSphereSpan(Vec4* p, Vec4* a, Vec4* b, f32 radius, s32 count, ColliderSpan* out)
{
    if (count <= 0) {
        return 0;
    }
    Vec4 ab;
    Vec4 pa;
    f32 roots[2];
    // Solve |a + t (b - a) - p| = radius for t.
    Vu0::Q(ab) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    Vu0::Q(pa) = Vu0::Sub(Vu0::Q(*a), Vu0::Q(*p));
    f32 c = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(pa), Vu0::Q(pa))) - radius * radius;
    f32 hb = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(ab), Vu0::Q(pa)));
    f32 ha = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(ab), Vu0::Q(ab)));
    f32 twoB = hb + hb;
    f32 disc = twoB * twoB - ha * (c * 4.0f);
    if (disc < 0.0001f) {
        return 0;
    }
    disc = Fpu::Sqrt(disc);
    f32 twoA = ha + ha;
    roots[0] = (-twoB - disc) / twoA;
    roots[1] = (-twoB + disc) / twoA;
    // Each root: its point on the line and its direction out from p.
    for (s32 j = 0; j < 2; j++) {
        f32 t = roots[j];
        out->time[j] = t;
        Vu0::Q(out->q[j]) = Vu0::MulXSum(Vu0::Q(*b), Vu0::Scalar(t), Vu0::Q(*a), Vu0::Scalar(1.0f - t));
        Vu0::Vec d = Vu0::Sub(Vu0::Vec::Of(out->q[j]), Vu0::Vec::Of(*p));
        *(Vu0::Vec*)&out->q[j + 2] = d;
        *(Vu0::Vec*)&out->q[j + 2] = Vu0::NormalizeOr(d, Vu0::Vec::Of(g_unitXVector));
    }
    out->spanKind = 1;
    return 1;
}

// The cut roots: the constant in the first register of max.s and min.s, the result in its register.
static inline f32 MaxF(f32 a, f32 b) { return a >? b; }
static inline f32 MinF(f32 a, f32 b) { return b <? a; }
// Intersects the segment a to b with the sphere of the given radius at p: solves the quadratic for
// the two times the line meets the sphere, clips them to the segment (0 to 1) and gives one span
// (kind 1) with the entry and exit points and the outward normals, or 0 for a miss.
s32 CollectBoundsSpans(Vec4* p, Vec4* a, Vec4* b, f32 radius, s32 count, ColliderSpan* out)
{
    if (count <= 0) {
        return 0;
    }
    Vec4 ab;
    Vec4 pa;
    f32 roots[2];
    // Solve |a + t (b - a) - p| = radius for t.
    Vu0::Q(ab) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    Vu0::Q(pa) = Vu0::Sub(Vu0::Q(*a), Vu0::Q(*p));
    f32 c = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(pa), Vu0::Q(pa))) - radius * radius;
    f32 hb = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(ab), Vu0::Q(pa)));
    f32 ha = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(ab), Vu0::Q(ab)));
    f32 twoB = hb + hb;
    f32 disc = twoB * twoB - ha * (c * 4.0f);
    if (disc < 0.0001f) {
        return 0;
    }
    disc = Fpu::Sqrt(disc);
    f32 twoA = ha + ha;
    f32 firstRoot = (-twoB - disc) / twoA;
    f32 secondRoot = (-twoB + disc) / twoA;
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
    for (s32 j = 0; j < 2; j++) {
        f32 t = roots[j];
        out->time[j] = t;
        Vu0::Q(out->q[j]) = Vu0::MulXSum(Vu0::Q(*b), Vu0::Scalar(t), Vu0::Q(*a), Vu0::Scalar(1.0f - t));
        Vu0::Vec d = Vu0::Sub(Vu0::Vec::Of(out->q[j]), Vu0::Vec::Of(*p));
        *(Vu0::Vec*)&out->q[j + 2] = d;
        *(Vu0::Vec*)&out->q[j + 2] = Vu0::NormalizeOr(d, Vu0::Vec::Of(g_unitXVector));
    }
    out->spanKind = 1;
    return 1;
}

// Whether the segment from-to, moved toward the bounds around center by the offset from its
// nearest point to center (at most reach long), hits them (CollectBoundsSpans).
s32 TestBoundsSegmentHit(void* center, void* from, void* to, s32 max, ColliderSpan* out, f32 radius, f32 reach)
{
    Vec4 nearest;
    Vec4 off;
    Vec4 movedFrom;
    Vec4 movedTo;
    f32 t;
    f32 dist;
    MeasurePointToSegment((Vec4*)center, (Vec4*)from, (Vec4*)to, &t, &dist);
    Vu0::Q(nearest) = Vu0::MulXSum(Vu0::Q(*(Vec4*)from), Vu0::Scalar(1.0f - t), Vu0::Q(*(Vec4*)to), Vu0::Scalar(t));
    Vu0::Q(off) = Vu0::Sub(Vu0::Q(*(Vec4*)center), Vu0::Q(nearest));
    ClampVectorLength(&off, &off, reach);
    Vu0::Q(movedFrom) = Vu0::Add(Vu0::Q(*(Vec4*)from), Vu0::Q(off));
    Vu0::Q(movedTo) = Vu0::Add(Vu0::Q(*(Vec4*)to), Vu0::Q(off));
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

// Intersects the segment a to b with the capsule of radius around the segment c to d. Finds the
// closest approach of the two lines, the span of the segment inside the capsule (time along a-b,
// parameter along c-d) clipped to both segments, and the entry and exit points with their surface
// normals. Gives 1 and writes one span into out (kind 2), or 0 for a miss.
s32 IntersectSegmentWithCapsule(Vec4* a, Vec4* b, Vec4* c, Vec4* d, f32 radius, s32 count, ColliderSpan* out)
{
    Vec4 cd;
    Vec4 ab;
    Vec4 ca;
    Vec4 n;
    Vec4 x;
    Vec4 m;
    Vec4 dir;
    f32 s;
    f32 u;
    if (count == 0)
        return 0;
    // The two lines' common normal and, unless they are parallel, their closest approach: s along
    // a-b, u along c-d, the normal turned to point from c-d toward a.
    Vu0::Q(cd) = Vu0::Sub(Vu0::Q(*d), Vu0::Q(*c));
    Vu0::Q(ab) = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    Vu0::Q(ca) = Vu0::Sub(Vu0::Q(*a), Vu0::Q(*c));
    Vu0::Q(n) = Vu0::Cross(Vu0::Q(cd), Vu0::Q(ab));
    f32 nn = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(n), Vu0::Q(n)));
    if (!(nn < 0.0001f)) {
        Vu0::Q(x) = Vu0::Cross(Vu0::Q(ca), Vu0::Q(ab));
        s = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(x), Vu0::Q(n))) / nn;
        Vu0::Q(x) = Vu0::Cross(Vu0::Q(ca), Vu0::Q(cd));
        f32 side = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(ca), Vu0::Q(n)));
        u = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(x), Vu0::Q(n))) / nn;
        if (side < 0.0f)
            Vu0::Q(n) = Vu0::MulX(Vu0::Q(n), Vu0::Scalar(-1.0f));
    }
    Vu0::Set(n, Vu0::NormalizeOr(Vu0::Q(n), Vu0::Q(g_unitZVector)));
    // Lines further apart than the radius miss.
    f32 h = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(ca), Vu0::Q(n)));
    if (radius < h)
        return 0;
    {
        u128 p = Vu0::Cross(Vu0::Q(n), Vu0::Q(ab));
        u128 pc = Vu0::Copy(p);
        Vu0::Q(m) = pc;
        Vu0::Set(m, NormalizeOfCopy(p, pc, Vu0::Q(g_unitYVector)));
    }
    // How far either side of the closest approach a-b stays inside the cylinder, as times along a-b
    // and parameters along c-d.
    f32 halfSpan = Fpu::Sqrt(radius * radius - h * h) / Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(cd), Vu0::Q(m)));
    f32 k = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(cd), Vu0::Q(ab)));
    f32 kk = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(ab), Vu0::Q(ab)));
    out->time[0] = s - halfSpan;
    out->time[1] = s + halfSpan;
    halfSpan = halfSpan * k;
    halfSpan = halfSpan / kk;
    out->param[0] = u - halfSpan;
    out->param[1] = u + halfSpan;
    // Cut the span to the capsule's own segment (parameter 0 to 1).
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
    // Then to the segment a-b (time 0 to 1).
    if (out->time[0] > out->time[1]) {
        f32 time1 = out->time[1];
        f32 time0 = out->time[0];
        f32 param0 = out->param[0];
        f32 param1 = out->param[1];
        out->time[0] = time1;
        out->time[1] = time0;
        out->param[0] = param1;
        out->param[1] = param0;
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
    Vu0::Q(dir) = Vu0::Q(ab);
    Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Q(dir), Vu0::Q(g_unitXVector)));
    for (s32 i = 0; i < 2; i++) {
        f32 ti = out->time[i];
        Vu0::Q(out->q[i]) = Vu0::MulXSum(Vu0::Vec::Of(*c), Vu0::Vec::Scalar(1.0f - ti), Vu0::Vec::Of(*d), Vu0::Vec::Scalar(ti)).q;
        if (out->param[0] == 0.0f) {
            Vu0::Q(out->q[i + 2]) = Vu0::MulX(Vu0::Vec::Of(dir), Vu0::Vec::Scalar(-1.0f)).q;
        } else if (out->param[0] == 1.0f) {
            *(Vec4*)&out->q[i + 2] = dir;
        } else {
            Vu0::Q(ca) = Vu0::Sub(Vu0::Vec::Of(out->q[i]), Vu0::Vec::Of(*a)).q;
            SplitVectorAlongAxis(&ca, &dir, 0, (Vec4*)&out->q[i + 2]);
            Vu0::Q(out->q[i + 2]) = Vu0::NormalizeOr(Vu0::Vec::Of(out->q[i + 2]), Vu0::Vec::Of(g_unitZVector)).q;
        }
    }
    out->spanKind = 2;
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
// end's time, point and normal, kind 4). Gives the number left.
s32 MergeOverlappingSpans(s32 count, ColliderSpan* spans)
{
    SpanEvent* mem;
    SpanEvent* rec;
    SpanEvent* end;
    ColliderSpan* dst;
    s32 i;
    s32 j;
    s32 depth;

    // Every span's start and end as an event.
    PushBackMemoryMark();
    mem = (SpanEvent*)AllocateBackMemory(count * 0x60);
    rec = mem;
    for (i = 0; i < count; i++) {
        for (j = 0; j < 2; j++) {
            rec->end = j;
            rec->time = spans[i].time[j];
            rec->point = spans[i].q[j];
            rec->normal = spans[i].q[j + 2];
            rec++;
        }
    }

    SortElements(mem, count * 2, 0x30, (s32 (*)(const void*, const void*))CompareSpanEndpoints);

    // Sweep the events in time order: a merged span opens with the first span to open and closes
    // with the last to close.
    dst = spans;
    end = rec;
    rec = mem;
    depth = 0;
    while (rec < end) {
        if (rec->end == 0) {
            depth++;
            if (depth == 1) {
                dst->time[0] = rec->time;
                dst->q[0] = rec->point;
                dst->q[2] = rec->normal;
                dst->spanKind = 4;
            }
        } else {
            depth--;
            if (depth == 0) {
                dst->time[1] = rec->time;
                dst->q[1] = rec->point;
                dst->q[3] = rec->normal;
                dst++;
            }
        }
        rec++;
    }

    PopBackMemoryMark();
    return dst - spans;
}

// Collects the spans where the segment p to q, thickened by radius, hits a collision tree: with the
// segment wholly inside the tree it is one span; otherwise the tree's spans plus those of the edge
// capsules (IntersectSegmentWithCapsule) of the tree's marked nodes, merged
// (MergeOverlappingSpans). Gives how many were written, at most max.
s32 TestTreeSegmentHit(SpanQuery* query, SpanSet* set, Vec4* from, Vec4* to, s32 max, ColliderSpan* out, f32 radius)
{
    Vec4 mid;
    SpanRecord* end;
    SpanRecord* recs;
    s32 total;
    s32 n;
    s32 i;
    if (max == 0) {
        return 0;
    }
    PushBackMemoryMark();
    // Ask the tree about the sphere around the segment's middle that holds the whole segment and
    // the radius.
    f32 h = 0.5f;
    u128 half = Vu0::Scalar(h);
    Vu0::Q(mid) = Vu0::MulXSum(Vu0::Q(*from), half, Vu0::Q(*to), half);
    f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(*from), Vu0::Q(*to))));
    end = (SpanRecord*)AllocateBackMemory(query->count * 12);
    recs = end;
    f32 halfLen = len * h;
    s32 kind = QueryPlaneTreePoint((PlaneTreeNode*)query->tree, &mid, halfLen + radius, (PlaneTreeOutput*)&end);
    switch (kind) {
    // Wholly outside: no span.
    case 1:
        total = 0;
        break;
    // Wholly inside: one span over the whole segment.
    case 0:
        FillMemory(out, 0, 0x70);
        total = 1;
        *(Vec4*)&out->q[0] = *from;
        *(Vec4*)&out->q[1] = *to;
        out->time[1] = 1.0f;
        break;
    // Crossing: the spans of the tree's faces it reached, then those of the capsules around the
    // edges between two reached faces (each face's edges once), merged as they come.
    case 2:
    default:
        n = end - recs;
        total = CollectTreeNodeSpans((FaceTreeNode*)((void*)(end - 1)), from, to, 0, max, out);
        for (i = 0; i < n; i++) {
            recs[i].obj->flags |= 0x100;
        }
        for (i = 0; i < n; i++) {
            SpanObject* spanObject = recs[i].obj;
            if ((spanObject->flags & 0x200) == 0) {
                spanObject->flags |= 0x200;
                for (SpanLink* l = spanObject->links; l != 0; l = l->next) {
                    SpanOther* other = &set->others[l->other];
                    if ((other->flags & 0x100) != 0) {
                        ColliderSpan* seg = out + total;
                        s32 got = IntersectSegmentWithCapsule(from, to, (Vec4*)(set->verts + l->vertA * 16), (Vec4*)(set->verts + l->vertB * 16), radius, max - total, seg);
                        if (got > 0) {
                            ColliderSpan* sp = seg;
                            ColliderSpan* segEnd = sp + got;
                            for (; sp < segEnd; sp++) {
                                f32 a = sp->param[0];
                                f32 b = sp->param[1];
                                sp->time[0] = a;
                                sp->time[1] = b;
                                if (b < a) {
                                    sp->time[0] = b;
                                    sp->time[1] = a;
                                }
                            }
                            total = MergeOverlappingSpans(total + got, out);
                        }
                    }
                }
            }
        }
        for (i = 0; i < n; i++) {
            recs[i].obj->flags &= 0xFCFF;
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
