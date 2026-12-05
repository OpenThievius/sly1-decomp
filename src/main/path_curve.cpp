// SPDX-License-Identifier: CC0-1.0
// Curves: piecewise-linear and spline tracks of keyed values (two kinds, made by CreatePathCurve,
// with the method tables g_pathCurveKind0Methods and g_pathCurveKind1Methods), and the segment-length and lookup helpers.
#include "common.h"
#include "asm_func.h"
#include "vu0.h"
#include "path_curve.h"
#include "shapes.h"
#include "placed_object.h"
#include "vu0.h"
#include "functions/buffered_stream.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/curve_segment.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/path_curve.h"
#include "functions/world.h"

// What the nearest-time search (FindLocalMinimum) passes its measure: the curve and two points,
// the ends of the segment MeasurePathCurveDistance measures against (FindPathCurveNearestTime), or
// the point and the anchor MeasureSplinePathDistance reads (FindSplinePathNearestTime).
struct NearestTimeQuery {
    PathCurve* curve;       // 0x00
    Vec4* first;            // 0x04: the segment's start, or the point
    Vec4* second;           // 0x08: the segment's end, or the anchor (a VectorConstraint)
    s32 pad;                // 0x0C
};

// What the nearest-time search writes back: the time it found, and three words no code reads.
struct NearestTimeResult {
    f32 time;               // 0x00
    s32 unused04;           // 0x04
    s32 unused08;           // 0x08
    s32 unused0C;           // 0x0C
};

// Slot 11 as ProjectOntoSplinePathNearLength calls it, with the time slot 6 returns: retail's call
// sets the point before the time ($f12) and the other five after it, the order of this type's
// parameters (the registers are those of slot 11's in any order).
typedef void (*SplineSlot11Fn)(PathCurve* self, Vec4* pos, f32 t, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength);

// A segment index and the fraction along it (FindNearestPathCurveSegment's two outputs).
struct SegmentFraction { s32 idx; f32 t; };

// An entry of a table of functions.
typedef void (*Fn_Table)();
typedef f32 (*MinimumFn)(void* ctx, f32 x);

extern const Fn_Table g_pathCurveKind0Methods[];
extern const Fn_Table g_pathCurveKind1Methods[];
extern const Vec4 g_unitXVector;

void FindLocalMinimum(MinimumFn fn, void* ctx, f32 x, f32 step, f32 lo, f32 hi, f32* outX, f32* outY);
void func_0014DB70(void);

// The length of the polyline through n points, giving the total and, when other is not null,
// the running length at each point.
f32 AccumulateSegmentLengths(s32 n, void* pointData, void* lengthData)
{
    Vec4* pts = (Vec4*)pointData;
    f32* lengths = (f32*)lengthData;
    Vec4 step;
    f32 total = 0.0f;
    if (lengths != 0) {
        lengths[0] = total;
    }
    for (s32 i = 1; i < n; i++) {
        Vu0::Q(step) = Vu0::Sub(Vu0::Q(pts[i]), Vu0::Q(pts[i - 1]));
        total += Vu0::ToFloat(Vu0::Length(Vu0::Q(step)));
        if (lengths != 0) {
            lengths[i] = total;
        }
    }
    return total;
}

// When wrap is set, brings x back into the table's first..last range by adding or subtracting
// the span; otherwise gives x unchanged.
f32 WrapCurveTime(s32 count, f32* table, s32 wrap, f32 time)
{
    if (wrap == 0) {
        return time;
    }
    f32 lo = table[0];
    f32 hi = table[count - 1];
    f32 span = hi - lo;
    if (time < lo) {
        do {
            time += span;
        } while (time < lo);
    }
    if (hi < time) {
        do {
            time -= span;
        } while (hi < time);
    }
    return time;
}

// Gives the index of the segment of the times that contains time (after wrapping it if wrap is set, or
// clamping to the last segment), and writes to lo the time past its start and to hi the segment's
// duration when given.
s32 FindPathCurveSegment(f32 time, s32 n, f32* times, s32 wrap, f32* lo, f32* hi)
{
    f32 wrapped = WrapCurveTime(n, times, wrap, time);
    s32 i = 1;
    while (i < n && !(wrapped < times[i])) i++;
    if (i >= n) i--;
    i--;
    if (lo) *lo = wrapped - times[i];
    if (hi) *hi = times[i + 1] - times[i];
    return i;
}

// Linear interpolation along a polyline of points at the time given (using the segment found by
// FindPathCurveSegment): writes the position to pos and the unit direction of the segment (or the x
// axis if it has no length) to tan; either may be null.
void InterpolatePathCurvePoint(f32 time, s32 count, Vec4* points, f32* times, s32 wrap, Vec4* pos, Vec4* tan)
{
    f32 lo;
    f32 hi;
    s32 i = FindPathCurveSegment(time, count, times, wrap, &lo, &hi);
    f32 fraction = lo / hi;
    if (pos) {
        Vu0::Q(*pos) = Vu0::MulXSum(Vu0::Q(points[i]), Vu0::Scalar(1.0f - fraction), Vu0::Q(points[i + 1]), Vu0::Scalar(fraction));
    }
    if (tan) {
        Vu0::Vec delta = Vu0::Sub(Vu0::Vec::Of(points[i + 1]), Vu0::Vec::Of(points[i]));
        *(Vu0::Vec*)tan = delta;
        *(Vu0::Vec*)tan = Vu0::NormalizeOr(delta, Vu0::Vec::Of(g_unitXVector));
    }
}

// The nearest point of a polyline to pos. The direction is stored, then stored again made unit
// length: as Vu0::Vec values, NormalizeOr's argument is a copy the compiler makes (its own
// vmove, a vu0 insn of latency 2), so sched2 issues the length's dot before the first store, as
// retail does (docs/TOOLCHAIN.md, "A compiler copy's latency in sched2").
void FindNearestPathCurveSegment(Vec4* pos, void* anchor, s32 n, Vec4* pts, Vec4* outPoint, Vec4* outDir, s32* outIdx, f32* outT)
{
    s32 best = -1;
    f32 frac = -1.0f;
    f32 bestDist = 3.4028234663852886e+38f;
    s32 count = n - 1;
    // Each segment (flattened by the anchor's constraint when given): the closest point on it.
    for (s32 i = 0; i < count; i++) {
        Vec4 toPos, pt, segment;
        Vu0::Q(toPos) = Vu0::Sub(Vu0::Q(*pos), Vu0::Q(pts[i]));
        Vu0::Q(segment) = Vu0::Sub(Vu0::Q(pts[i + 1]), Vu0::Q(pts[i]));
        if (anchor != 0) {
            ConstrainVectorByAnchor((VectorConstraint*)anchor, &toPos, &toPos, 0);
            ConstrainVectorByAnchor((VectorConstraint*)anchor, &segment, &segment, 0);
        }
        Vu0::Vec ev = Vu0::Vec::Of(segment);
        Vu0::Vec len = Vu0::Length(ev);
        f32 lenF = Vu0::ToFloatMoved(len);
        Vu0::Vec unit;
        unit.q = Vu0::DivX(ev.q, len.q);
        {
            Vec4 segmentCopy;
            Vu0::Q(segmentCopy) = ev.q;
        }
        f32 along = Vu0::ToFloat(Vu0::Dot(unit, Vu0::Vec::Of(toPos)));
        Vu0::Q(segment) = unit.q;
        f32 clamped = along;
        if (along < 0.0f) {
            clamped = 0.0f;
        } else if (lenF < along) {
            clamped = lenF;
        }
        Vu0::Q(pt) = Vu0::MulAddX(Vu0::Q(toPos), Vu0::Q(segment), Vu0::Scalar(-clamped));
        f32 dist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(pt), Vu0::Q(pt)));
        if (dist < bestDist) {
            frac = clamped / lenF;
            bestDist = dist;
            best = i;
        }
    }
    // The winner's point, fraction and direction.
    if (outIdx != 0) {
        *outIdx = best;
    }
    if (outT != 0) {
        *outT = frac;
    }
    if (outPoint != 0) {
        Vu0::Q(*outPoint) = Vu0::MulXSum(Vu0::Q(pts[best]), Vu0::Scalar(1.0f - frac), Vu0::Q(pts[best + 1]), Vu0::Scalar(frac));
    }
    if (outDir != 0) {
        Vu0::Vec dir = Vu0::Sub(Vu0::Vec::Of(pts[best + 1]), Vu0::Vec::Of(pts[best]));
        *(Vu0::Vec*)outDir = dir;
        *(Vu0::Vec*)outDir = Vu0::NormalizeOr(dir, Vu0::Vec::Of(g_unitXVector));
    }
}

// The point at the fraction along the polyline nearest pos, walking from segment idx backwards or
// forwards (wrapping when wrap is set), and the segment's unit direction. As in FindNearestPathCurveSegment, the
// vectors are Vu0::Vec values: the loop is then big enough at the loop pass that loop.c hoists
// only &toPos (its life is long enough) and leaves n - 2 and 0.0f in the loop, and the address is
// set before the loop's NOTE_INSN_LOOP_BEG, so sched2 interleaves it with the saves
// (docs/TOOLCHAIN.md, "Loops").
void WalkToNearestPathCurveSegment(Vec4* pos, void* anchor, s32 n, Vec4* pts, s32 idx, s32 wrap, Vec4* outPoint, Vec4* outDir, s32* outIdx, f32* outT)
{
    s32 back = 0;
    s32 fwd = 0;
    f32 frac;
    Vec4 segment;
    // Step back while pos lies before the segment, forward while past its end, stopping at an
    // open end or on turning round.
    for (;;) {
        Vec4 toPos, segmentCopy;
        *(Vu0::Vec*)&toPos = Vu0::Sub(Vu0::Vec::Of(*pos), Vu0::Vec::Of(pts[idx]));
        *(Vu0::Vec*)&segment = Vu0::Sub(Vu0::Vec::Of(pts[idx + 1]), Vu0::Vec::Of(pts[idx]));
        if (anchor != 0) {
            ConstrainVectorByAnchor((VectorConstraint*)anchor, &toPos, &toPos, 0);
            ConstrainVectorByAnchor((VectorConstraint*)anchor, &segment, &segment, 0);
        }
        Vu0::Vec ev = Vu0::Vec::Of(segment);
        Vu0::Vec len = Vu0::Length(ev);
        f32 lenF = Vu0::ToFloatMoved(len);
        Vu0::Vec unit;
        unit.q = Vu0::DivX(ev.q, len.q);
        f32 along = Vu0::ToFloat(Vu0::Dot(unit, Vu0::Vec::Of(toPos)));
        *(Vu0::Vec*)&segmentCopy = ev;
        *(Vu0::Vec*)&segment = unit;
        if (along < 0.0f) {
            if (fwd != 0) {
                frac = 0.0f;
                break;
            }
            if (idx > 0) {
                idx--;
            } else if (wrap != 0) {
                idx = n - 2;
            } else {
                frac = 0.0f;
                break;
            }
            back = 1;
            continue;
        }
        if (!(lenF < along)) {
            frac = along / lenF;
            break;
        }
        if (back != 0) {
            frac = 1.0f;
            break;
        }
        if (idx < n - 2) {
            idx++;
        } else if (wrap != 0) {
            idx = 0;
        } else {
            frac = 1.0f;
            break;
        }
        fwd = 1;
    }
    // The point, fraction and direction found.
    if (outIdx != 0) {
        *outIdx = idx;
    }
    if (outT != 0) {
        *outT = frac;
    }
    if (outPoint != 0) {
        Vu0::Q(*outPoint) = Vu0::MulXSum(Vu0::Q(pts[idx]), Vu0::Scalar(1.0f - frac), Vu0::Q(pts[idx + 1]), Vu0::Scalar(frac));
    }
    if (outDir != 0) {
        Vu0::Vec dir = Vu0::Sub(Vu0::Vec::Of(pts[idx + 1]), Vu0::Vec::Of(pts[idx]));
        *(Vu0::Vec*)outDir = dir;
        *(Vu0::Vec*)outDir = Vu0::NormalizeOr(dir, Vu0::Vec::Of(g_unitXVector));
    }
}

// Transforms count points in place by the matrix of an object (TransformMatrixByObject), as
// positions (w = 1).
void TransformPointArray(s32 count, Quad16* dst, void* transform, void* self)
{
    Quad16 mat[4];
    Quad16 transformed;

    TransformMatrixByObject((u8*)self, transform, mat);
    if (count > 0) {
        do {
            TransformByMatrixWithW(mat, (Vec4*)dst, 1.0f, (Vec4*)&transformed);
            *dst = transformed;
            dst++;
            count--;
        } while (count != 0);
    }
}

// Allocates a path curve of kind 0 (a polyline, 0x1C bytes) or kind 1 (a spline, 0x1D0 bytes)
// with its method table; any other kind gives null.
PathCurve* CreatePathCurve(s32 kind)
{
    PathCurve* curve;
    switch (kind) {
    case 0:
        curve = (PathCurve*)AllocateZeroedFrontMemory(0x1C);
        curve->vt = (const PathCurveVt*)((u8*)g_pathCurveKind0Methods);
        break;
    case 1:
        curve = (PathCurve*)AllocateZeroedFrontMemory(0x1D0);
        curve->vt = (const PathCurveVt*)((u8*)g_pathCurveKind1Methods);
        break;
    default:
        curve = 0;
        break;
    }
    if (curve != 0) {
        curve->kind = kind;
    }
    return curve;
}

// The base curve method for the length at a time: 0 (the kinds override it).
f32 GetBaseCurveLengthAtTime(void)
{
    return 0.0f;
}

// The base curve method for the time at a length: 0 (the kinds override it).
f32 GetBaseCurveTimeAtLength(void)
{
    return 0.0f;
}

// The segment that the time falls in and the fraction of it, by the time table (wrapping when the
// curve wraps).
s32 FindPathCurveSegmentByTime(PathCurve* self, f32 time, f32* offset, f32* duration)
{
    return FindPathCurveSegment(time, self->count, self->times, self->wrap, offset, duration);
}

// The segment that the arc length falls in and the fraction of it, by the length table.
s32 FindPathCurveSegmentByLength(PathCurve* self, f32 length, f32* offset, f32* span)
{
    return FindPathCurveSegment(length, self->count, self->lengths, self->wrap, offset, span);
}

// The squared distance from the curve's sampled point to the query's point (first), with the
// difference constrained by the anchor (second) first when there is one. Each branch returns its own
// conversion: sched2 then schedules the mtc1 inside each branch, ahead of the epilogue's
// restores, and jump2's cross-jumping merges the two tails afterwards (docs/TOOLCHAIN.md).
f32 MeasureSplinePathDistance(NearestTimeQuery* self, f32 time)
{
    Vec4 sample;
    Vec4 diff;
    if (self->curve->vt->sampleAtTime)
        self->curve->vt->sampleAtTime(self->curve, time, &sample, 0);
    if (self->second != 0) {
        Vu0::Q(diff) = Vu0::Sub(Vu0::Q(sample), Vu0::Q(*self->first));
        ConstrainVectorByAnchor((VectorConstraint*)self->second, &diff, &diff, 0);
        return Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(diff), Vu0::Q(diff)));
    }
    u128 diffQ = Vu0::Sub(Vu0::Q(sample), Vu0::Q(*self->first));
    return Vu0::ToFloatMoved(Vu0::Dot(diffQ, diffQ));
}

// The curve's last key time.
f32 GetPathCurveEndTime(PathCurve* self) { u32 address = self->count * 4 + (u32)self->times; return *(f32*)(address - 4); }

// The curve's total length (the last entry of the length table).
f32 GetPathCurveEndLength(PathCurve* self) { u32 address = self->count * 4 + (u32)self->lengths; return *(f32*)(address - 4); }

LINKER_REMNANT(func_0014DB70);

// The distance from the query's point to its segment first..second, measured from the curve's sample
// (slot 1 of its table); used when searching for the nearest time.
f32 MeasurePathCurveDistance(NearestTimeQuery* self, f32 time)
{
    Vec4 sample;
    f32 segmentParam;
    f32 distance;
    if (self->curve->vt->sampleAtTime)
        self->curve->vt->sampleAtTime(self->curve, time, &sample, 0);
    MeasurePointToSegment(&sample, self->first, self->second, &segmentParam, &distance);
    return distance;
}

// Finds the time at which the path curve is closest to the segment segStart, segEnd, by a local minimum
// search from the time startTime (initial step a tenth of the first interval, limited to the curve's
// times unless it wraps). Gives the curve's position and direction there (outPos, outDir) by method 1, the
// time (outTime) and its length along the curve (outLength).
void FindPathCurveNearestTime(PathCurve* self, Vec4* segStart, Vec4* segEnd, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength, f32 startTime)
{
    NearestTimeQuery query;
    NearestTimeResult result;
    f32 step;
    f32 firstTime;
    void (*fn)(PathCurve*, f32, Vec4*, Vec4*);

    query.curve = self;
    query.first = segStart;
    query.second = segEnd;
    firstTime = self->times[0];
    step = (self->times[1] - firstTime) * 0.1f;
    FindLocalMinimum((MinimumFn)MeasurePathCurveDistance, &query, startTime, step, self->wrap ? -3.4028235e+38f : firstTime, self->wrap ? 3.4028235e+38f : self->times[self->count - 1], (f32*)&result, 0);
    if (outPos != 0 || outDir != 0) {
        fn = self->vt->sampleAtTime;
        if (fn != 0) {
            fn(self, result.time, outPos, outDir);
        }
    }
    if (outTime != 0) {
        *outTime = result.time;
    }
    if (outLength != 0) {
        *outLength = self->vt->lengthAtTime(self, result.time);
    }
}

LINKER_REMNANT(func_0014DCF8);

// The step for searches along the curve: a tenth of the first key interval.
f32 GetPathCurveSearchStep(PathCurve* self)
{
    f32* times = self->times;
    f32 second = times[1]; f32 first = times[0]; return (second - first) * 0.1f;
}

// Reads a polyline path from the stream: the wrap flag, the point count, and each point's time and
// position; then calls the curve's method 9 (which fills the lengths).
void ReadPathCurve(PathCurve* self, BufferedStream* src)
{
    self->wrap = ReadBufferedU8(src);
    s32 n = ReadBufferedU8(src);
    self->count = n;
    self->times = (f32*)AllocateFrontMemory(n * 4);
    self->lengths = (f32*)AllocateFrontMemory(self->count * 4);
    self->points = AllocateFrontMemory(self->count * 16);
    for (s32 i = 0; i < self->count; i++) {
        self->times[i] = ReadBufferedFloat(src);
        ReadBufferedVector3(src, (u8*)self->points + i * 16);
    }
    f32 (*fn)(PathCurve*) = self->vt->fillLengths;
    if (fn) fn(self);
}

// The position and tangent of the curve at the time given (interpolated between the keys).
void SamplePathCurveAtTime(PathCurve* self, f32 time, Vec4* pos, Vec4* tan)
{
    InterpolatePathCurvePoint(time, self->count, (Vec4*)self->points, self->times, self->wrap, pos, tan);
}

// The position and tangent of the curve at the arc length given.
void SamplePathCurveAtLength(PathCurve* self, f32 length, Vec4* pos, Vec4* tan)
{
    InterpolatePathCurvePoint(length, self->count, (Vec4*)self->points, self->lengths, self->wrap, pos, tan);
}

// Draws one segment of the path curve as a line from point idx to the next one (the first one, when
// wrap is set, for the last; otherwise nothing), with the points transformed by matrix, in
// the colour at color.
void DrawPathCurveSegment(PathCurve* self, s32 idx, Quad16* matrix, u8* camera, void* color, s32 depthTest)
{
    Quad16 from;
    Quad16 to;
    U32P lineColor;
    s32 next;

    if (idx == self->count - 1) {
        next = 0;
        if (self->wrap == 0) {
            return;
        }
    } else {
        next = idx + 1;
    }
    TransformByMatrixWithW(matrix, (const Vec4*)((u8*)self->points + (idx << 4)), 1.0f, (Vec4*)&from);
    TransformByMatrixWithW(matrix, (const Vec4*)((u8*)self->points + (next << 4)), 1.0f, (Vec4*)&to);
    lineColor = *(U32P*)color;
    DrawProjectedLine((ClipPoint*)&from, (ClipPoint*)&to, (PackedColor*)&lineColor, camera, depthTest);
}

// Moves all the curve's points from one frame to another (TransformPointArray).
void TransformPathCurvePoints(PathCurve* self, Mat4A* from, Mat4A* to) { TransformPointArray(self->count,(Quad16*)self->points,from,to); }

// The arc length at the time given, interpolating the length table linearly between keys.
f32 GetPathCurveLengthAtTime(PathCurve* self, f32 time)
{
    f32 offset, duration;
    s32 i = FindPathCurveSegmentByTime(self, time, &offset, &duration);
    f32 fraction = offset / duration;
    return (1.0f - fraction) * self->lengths[i] + fraction * self->lengths[i + 1];
}

// The time at which the curve has run the arc length given, interpolating the time table linearly.
f32 GetPathCurveTimeAtLength(PathCurve* self, f32 length)
{
    f32 lo, hi;
    s32 idx = FindPathCurveSegmentByLength(self, length, &lo, &hi);
    f32 fraction = lo / hi;
    return (1.0f - fraction) * self->times[idx] + fraction * self->times[idx + 1];
}

// Fills the curve's length table from its points and gives back the total length.
f32 FillPathCurveLengths(PathCurve* self)
{
    return AccumulateSegmentLengths(self->count, self->points, self->lengths);
}

// Finds the point of the path curve nearest to pos (outPos and outDir are those of
// FindNearestPathCurveSegment) and gives its time and its length along the curve, interpolated
// between the segment's two points.
void FindPathCurveNearestPoint(PathCurve* self, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    SegmentFraction nearest;
    FindNearestPathCurveSegment(pos, anchor, self->count, (Vec4*)self->points, outPos, outDir, &nearest.idx, &nearest.t);
    if (outLength) {
        *outLength = (1.0f - nearest.t) * self->lengths[nearest.idx] + nearest.t * self->lengths[nearest.idx + 1];
    }
    if (outTime) {
        *outTime = (1.0f - nearest.t) * self->times[nearest.idx] + nearest.t * self->times[nearest.idx + 1];
    }
}

// Finds the point of the path curve nearest to pos, looking from the segment of the time given outwards,
// and gives its position and direction and its time and length along the curve, interpolated
// between the two points of the segment found.
void ProjectOntoPathCurveNearTime(PathCurve* self, f32 time, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    s32 idx = FindPathCurveSegment(time, self->count, self->times, self->wrap, 0, 0);
    s32 segment;
    f32 fraction;
    WalkToNearestPathCurveSegment(pos, anchor, self->count, (Vec4*)self->points, idx, self->wrap, outPos, outDir, &segment, &fraction);
    if (outLength) *outLength = (1.0f - fraction) * self->lengths[segment] + fraction * self->lengths[segment + 1];
    if (outTime) *outTime = (1.0f - fraction) * self->times[segment] + fraction * self->times[segment + 1];
}

// The same as ProjectOntoPathCurveNearTime, but the starting segment is the one at length t along
// the curve rather than at time t.
void ProjectOntoPathCurveNearLength(PathCurve* self, f32 length, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    s32 idx = FindPathCurveSegment(length, self->count, self->lengths, self->wrap, 0, 0);
    s32 segment;
    f32 fraction;
    WalkToNearestPathCurveSegment(pos, anchor, self->count, (Vec4*)self->points, idx, self->wrap, outPos, outDir, &segment, &fraction);
    if (outLength) *outLength = (1.0f - fraction) * self->lengths[segment] + fraction * self->lengths[segment + 1];
    if (outTime) *outTime = (1.0f - fraction) * self->times[segment] + fraction * self->times[segment + 1];
}

// Reads a spline path from the stream: the wrap flag, the point count, and for each point its time,
// position, in tangent and out tangent. Calls the curve's method 9 (which fills the lengths) and
// resets the segment cache.
void ReadSplinePathCurve(SplinePathCurve* self, BufferedStream* src)
{
    self->wrap = ReadBufferedU8(src);
    s32 n = ReadBufferedU8(src);
    self->count = n;
    self->times = (f32*)AllocateFrontMemory(n * 4);
    self->lengths = (f32*)AllocateFrontMemory(self->count * 4);
    self->points = AllocateFrontMemory(self->count * 16);
    self->inTan = AllocateFrontMemory(self->count * 16);
    self->outTan = AllocateFrontMemory(self->count * 16);
    for (s32 i = 0; i < self->count; i++) {
        self->times[i] = ReadBufferedFloat(src);
        ReadBufferedVector3(src, (u8*)self->points + i * 16);
        ReadBufferedVector3(src, (u8*)self->inTan + i * 16);
        ReadBufferedVector3(src, (u8*)self->outTan + i * 16);
    }
    f32 (*fn)(PathCurve*) = self->vt->fillLengths;
    if (fn) fn(self);
    ResetSplineSegmentCache(self);
}

// Forgets which segment the spline has sampled, so the next SampleSplineSegment samples again.
void ResetSplineSegmentCache(SplinePathCurve* self) { self->sampledSegment = -1; }

// Samples segment i of the spline at 20 points into its cache and totals their lengths, unless
// segment i is already the cached one.
void SampleSplineSegment(SplinePathCurve* self, s32 i)
{
    if (i != self->sampledSegment) {
        f32 duration = self->times[i + 1] - self->times[i];
        s32 off = i * 16;
        SampleCurvePoints(duration, (const Vec4*)((u8*)self->points + off), (const Vec4*)((u8*)self->outTan + off), (const Vec4*)((u8*)self->points + (off + 16)), (const Vec4*)((u8*)self->inTan + (off + 16)), 20, (CurvePoint*)self->samples, 0.0f, duration);
        AccumulateSegmentLengths(20, self->samples, self->sampleLengths);
        self->sampledSegment = i;
    }
}

// Evaluates the spline path at the time given: finds its segment, evaluates the Hermite segment between its
// points and tangents (outputs to pos), and writes the normalised direction (the x axis if zero) to
// dir if given.
void SampleSplinePathAtTime(SplinePathCurve* self, f32 time, Vec4* pos, Vec4* dir)
{
    f32 offset;
    f32 duration;
    s32 i = FindPathCurveSegmentByTime(self, time, &offset, &duration);
    s32 off = i * 16;
    s32 next = off + 16;
    EvaluateHermiteVectorSegment(duration, offset, 1.0f, (const Vec4*)((u8*)self->points + off), (const Vec4*)((u8*)self->outTan + off), (const Vec4*)((u8*)self->points + next), (const Vec4*)((u8*)self->inTan + next), pos, dir, 0);
    if (dir) {
        u128 direction = Vu0::Q(*dir);
        u128 fb = Vu0::Q(g_unitXVector);
        Vu0::Q(*dir) = Vu0::NormalizeOrMoved(direction, fb);
    }
}

// Samples the spline at the arc length given: converts it to a time (slot 6, the length passed
// on in $f12) and calls the sampling slot 1 with it.
void SampleSplinePathAtLength(SplinePathCurve* self, f32 length, Vec4* pos, Vec4* dir)
{
    f32 time = self->vt->timeAtLength(self, length);
    void (*fn)(PathCurve*, f32, Vec4*, Vec4*) = self->vt->sampleAtTime;
    if (fn) {
        fn(self, time, pos, dir);
    }
}

// The segment from key idx to the next as a curve through matrix: its two points and
// their tangents, drawn in the color at colorPtr.
void DrawSplinePathSegment(SplinePathCurve* self, s32 idx, Quad16* matrix, u8* camera, void* colorPtr)
{
    Vec4 from;
    Vec4 to;
    Vec4 ta;
    Vec4 tb;
    if (idx != self->count - 1) {
        s32 next = idx + 1;
        f32 dt = self->times[next] - self->times[idx];
        Vu0::Q(from) = Vu0::Transform(*matrix, Vu0::Q(((Vec4*)self->points)[idx]), 1.0f);
        Vu0::Q(to) = Vu0::Transform(*matrix, Vu0::Q(((Vec4*)self->points)[idx + 1]), 1.0f);
        Vu0::Q(ta) = Vu0::Rotate(*matrix, Vu0::Q(((Vec4*)self->outTan)[idx]));
        Vu0::Q(tb) = Vu0::Rotate(*matrix, Vu0::Q(((Vec4*)self->inTan)[idx + 1]));
        U32P color = *(U32P*)colorPtr;
        DrawProjectedCurve(&from, &ta, &to, &tb, &color, camera, 1, dt);
    }
}

// Moves every point of the spline path from one frame to another by the matrix between them,
// rotating the tangents too, and resets the segment cache.
void TransformSplinePathPoints(SplinePathCurve* self, Mat4A* from, Mat4A* to)
{
    Vec4 matrix[4];
    s32 i;
    TransformMatrixByObject((u8*)to, from, (Quad16*)matrix);
    Mat3* rot = (Mat3*)matrix;
    for (i = 0; i < self->count; i++) {
        u8* point = (u8*)self->points + (i << 4);
        TransformByMatrixWithW((const Quad16*)matrix, (const Vec4*)point, 1.0f, (Vec4*)point);
        Vu0::Q(((Vec4*)self->inTan)[i]) = Vu0::Rotate(*rot, Vu0::Q(((Vec4*)self->inTan)[i]));
        Vu0::Q(((Vec4*)self->outTan)[i]) = Vu0::Rotate(*rot, Vu0::Q(((Vec4*)self->outTan)[i]));
    }
    ResetSplineSegmentCache(self);
}

// The arc length of the spline up to the time given: the table's value at the segment start plus the
// part of the segment before it.
f32 GetSplineLengthAtTime(SplinePathCurve* self, f32 time)
{
    f32 offset, duration;
    s32 i = FindPathCurveSegmentByTime(self, time, &offset, &duration);
    u32 off = i * 16;
    f32 partial = MeasureCurveSegmentLength((const Vec4*)((u8*)self->points + off), (const Vec4*)((u8*)self->outTan + off),
                          (const Vec4*)((u8*)self->points + (off + 16)), (const Vec4*)((u8*)self->inTan + (off + 16)), duration, offset);
    return partial + self->lengths[i];
}

// The curve time at which the spline has run the given arc length: finds the segment, samples it
// at 20 points and interpolates inside the sampled lengths.
f32 GetSplineTimeAtLength(SplinePathCurve* self, f32 length)
{
    f32 lo, offset, span;
    s32 idx = FindPathCurveSegmentByLength(self, length, &lo, 0);
    SampleSplineSegment(self, idx);
    s32 n = FindPathCurveSegment(lo, 20, self->sampleLengths, 0, &offset, &span);
    f32 fraction = offset / span;
    f32 sampleFraction = ((f32)n + fraction) * 0.0526315793f;
    return (1.0f - sampleFraction) * self->times[idx] + sampleFraction * self->times[idx + 1];
}

// Fills the spline's cumulative length table: the length of each Hermite segment (between
// consecutive points, with their tangents, over the segment's time span) added to the last.
void FillSplinePathLengths(SplinePathCurve* self)
{
    *(s32*)self->lengths = 0;
    s32 last = self->count - 1;
    for (s32 i = 0; i < last; i++) {
        f32 duration = self->times[i + 1] - self->times[i];
        s32 off = i * 16;
        f32 segmentLength = MeasureCurveSegmentLength((const Vec4*)((u8*)self->points + off), (const Vec4*)((u8*)self->outTan + off),
                              (const Vec4*)((u8*)self->points + (off + 16)), (const Vec4*)((u8*)self->inTan + (off + 16)), duration, duration);
        self->lengths[i + 1] = self->lengths[i] + segmentLength;
    }
}

// Finds the point of the spline path nearest to pos: first the control point with the smallest
// squared distance (optionally with the difference constrained by an anchor), then the nearest time
// is refined from that point's time with FindSplinePathNearestTime. The outputs are those of
// that function.
void FindSplinePathNearestPoint(SplinePathCurve* self, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    Vec4 diff;
    s32 best = -1;
    f32 bestDist = 3.4028235e+38f;
    s32 i = self->count;
    while (--i >= 0) {
        f32 dist;
        if (anchor != 0) {
            Vu0::Q(diff) = Vu0::Sub(Vu0::Q(*pos), Vu0::Q(((Vec4*)self->points)[i]));
            ConstrainVectorByAnchor(anchor, &diff, &diff, 0);
            dist = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(diff), Vu0::Q(diff)));
        } else {
            u128 diffQ = Vu0::Sub(Vu0::Q(*pos), Vu0::Q(((Vec4*)self->points)[i]));
            dist = Vu0::ToFloatMoved(Vu0::Dot(diffQ, diffQ));
        }
        if (dist < bestDist) {
            bestDist = dist;
            best = i;
        }
    }
    FindSplinePathNearestTime(self, self->times[best], pos, anchor, outPos, outDir, outTime, outLength);
}

// The spline version of FindPathCurveNearestTime: a local minimum search from time startTime of the
// distance measured by MeasureSplinePathDistance, then the position and direction, the time and
// the length at the minimum.
void FindSplinePathNearestTime(SplinePathCurve* self, f32 startTime, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    NearestTimeQuery query;
    NearestTimeResult result;
    f32 step;
    f32 firstTime;
    void (*fn)(PathCurve*, f32, Vec4*, Vec4*);

    query.curve = self;
    query.first = pos;
    query.second = (Vec4*)anchor;
    firstTime = self->times[0];
    step = (self->times[1] - firstTime) * 0.1f;
    FindLocalMinimum((MinimumFn)MeasureSplinePathDistance, &query, startTime, step, self->wrap ? -3.4028235e+38f : firstTime, self->wrap ? 3.4028235e+38f : self->times[self->count - 1], (f32*)&result, 0);
    if (outPos != 0 || outDir != 0) {
        fn = self->vt->sampleAtTime;
        if (fn != 0) {
            fn(self, result.time, outPos, outDir);
        }
    }
    if (outTime != 0) {
        *outTime = result.time;
    }
    if (outLength != 0) {
        *outLength = self->vt->lengthAtTime(self, result.time);
    }
}

// Calls slot 11 of the curve's table (if it has one) with the time of the length given (slot 6)
// and the six other arguments passed on unchanged.
void ProjectOntoSplinePathNearLength(SplinePathCurve* self, f32 length, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    f32 time = self->vt->timeAtLength(self, length);
    SplineSlot11Fn fn = (SplineSlot11Fn)self->vt->findNearestNearTime;
    if (fn != 0) {
        fn(self, pos, time, anchor, outPos, outDir, outTime, outLength);
    }
}
