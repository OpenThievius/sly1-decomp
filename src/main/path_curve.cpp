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
#include "math_constants.h"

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

// The bound the nearest-point searches start from, and the search range of a wrapping curve.
#define PATH_CURVE_FAR F32_MAX
// The searches along a curve step by this fraction of its first key interval.
#define PATH_CURVE_SEARCH_STEP_FRACTION 0.1f
// The fraction of a spline segment between two of its samples: 1 / (SPLINE_SEGMENT_SAMPLE_COUNT - 1).
#define SPLINE_SAMPLE_SPACING 0.0526315793f

// The value fraction of the way through segment of a key table (times or arc lengths). A macro:
// as an inline function the two keys load into each other's registers.
#define INTERPOLATE_KEYS(keys, segment, fraction) \
    ((1.0f - (fraction)) * (keys)[segment] + (fraction) * (keys)[(segment) + 1])

void FindLocalMinimum(MinimumFn fn, void* ctx, f32 x, f32 step, f32 lo, f32 hi, f32* outX, f32* outY);
void func_0014DB70(void);

// The length of the polyline through count points, giving the total and, when lengthData is not
// null, writing the running length at each point there.
f32 AccumulateSegmentLengths(s32 count, void* pointData, void* lengthData)
{
    Vec4* points = (Vec4*)pointData;
    f32* lengths = (f32*)lengthData;
    Vec4 step;
    f32 total = 0.0f;
    if (lengths != 0) {
        lengths[0] = total;
    }
    for (s32 i = 1; i < count; i++) {
        Vu0::Q(step) = Vu0::Sub(Vu0::Q(points[i]), Vu0::Q(points[i - 1]));
        total += Vu0::ToFloat(Vu0::Length(Vu0::Q(step)));
        if (lengths != 0) {
            lengths[i] = total;
        }
    }
    return total;
}

// When wrap is set, brings time back into the table's first..last range by adding or subtracting
// the span; otherwise gives it unchanged.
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

// Gives the index of the segment of the key table that contains time (after wrapping it if wrap is
// set, or clamping to the last segment), and writes to outOffset the time past the segment's start
// and to outDuration its duration when given.
s32 FindPathCurveSegment(f32 time, s32 count, f32* keys, s32 wrap, f32* outOffset, f32* outDuration)
{
    f32 wrapped = WrapCurveTime(count, keys, wrap, time);
    // Find the first key after the time (the end of its segment; past the last key, the last
    // one), then step back to the segment's starting key. One variable throughout: a second for
    // the start gives it its own register.
    s32 segment = 1;
    while (segment < count && !(wrapped < keys[segment])) segment++;
    if (segment >= count) segment--;
    segment--;
    if (outOffset) *outOffset = wrapped - keys[segment];
    if (outDuration) *outDuration = keys[segment + 1] - keys[segment];
    return segment;
}

// Linear interpolation along a polyline of points at the time given (using the segment found by
// FindPathCurveSegment): writes the position to pos and the unit direction of the segment (or the x
// axis if it has no length) to tan; either may be null. The direction is stored twice for the
// reason FindNearestPathCurveSegment gives.
void InterpolatePathCurvePoint(f32 time, s32 count, Vec4* points, f32* times, s32 wrap, Vec4* pos, Vec4* tan)
{
    f32 offset;
    f32 duration;
    s32 segment = FindPathCurveSegment(time, count, times, wrap, &offset, &duration);
    f32 fraction = offset / duration;
    if (pos) {
        Vu0::Q(*pos) = Vu0::MulXSum(Vu0::Q(points[segment]), Vu0::Scalar(1.0f - fraction), Vu0::Q(points[segment + 1]), Vu0::Scalar(fraction));
    }
    if (tan) {
        Vu0::Vec delta = Vu0::Sub(Vu0::Vec::Of(points[segment + 1]), Vu0::Vec::Of(points[segment]));
        *(Vu0::Vec*)tan = delta;
        *(Vu0::Vec*)tan = Vu0::NormalizeOr(delta, Vu0::Vec::Of(g_unitXVector));
    }
}

// The nearest point of a polyline of count points to pos (each difference flattened by anchor's
// constraint when given): writes the segment, the fraction along it, the point and the segment's
// unit direction, each when its pointer is not null (FindPathCurveNearestPoint calls it). The
// direction is stored, then stored again made unit length: as Vu0::Vec values, NormalizeOr's
// argument is a copy the compiler makes (its own vmove, a vu0 insn of latency 2), so sched2
// issues the length's dot before the first store, as retail does (docs/TOOLCHAIN.md, "A
// compiler copy's latency in sched2").
void FindNearestPathCurveSegment(Vec4* pos, void* anchor, s32 count, Vec4* points, Vec4* outPoint, Vec4* outDir, s32* outSegment, f32* outFraction)
{
    s32 best = -1;
    f32 bestFraction = -1.0f;
    f32 bestDistSq = PATH_CURVE_FAR;
    s32 segmentCount = count - 1;
    // Each segment (flattened by the anchor's constraint when given): the closest point on it.
    for (s32 i = 0; i < segmentCount; i++) {
        Vec4 toPos, away, segment;
        Vu0::Q(toPos) = Vu0::Sub(Vu0::Q(*pos), Vu0::Q(points[i]));
        Vu0::Q(segment) = Vu0::Sub(Vu0::Q(points[i + 1]), Vu0::Q(points[i]));
        if (anchor != 0) {
            ConstrainVectorByAnchor((VectorConstraint*)anchor, &toPos, &toPos, 0);
            ConstrainVectorByAnchor((VectorConstraint*)anchor, &segment, &segment, 0);
        }
        Vu0::Vec segmentVec = Vu0::Vec::Of(segment);
        Vu0::Vec lengthVec = Vu0::Length(segmentVec);
        f32 length = Vu0::ToFloatMoved(lengthVec);
        Vu0::Vec unit;
        unit.q = Vu0::DivX(segmentVec.q, lengthVec.q);
        {
            // Retail stores the unnormalised segment to a stack slot it never reads.
            Vec4 segmentCopy;
            Vu0::Q(segmentCopy) = segmentVec.q;
        }
        // How far along the segment pos projects, kept within its ends.
        f32 along = Vu0::ToFloat(Vu0::Dot(unit, Vu0::Vec::Of(toPos)));
        Vu0::Q(segment) = unit.q;
        f32 clamped = along;
        if (along < 0.0f) {
            clamped = 0.0f;
        } else if (length < along) {
            clamped = length;
        }
        // The squared distance from that point to pos.
        Vu0::Q(away) = Vu0::MulAddX(Vu0::Q(toPos), Vu0::Q(segment), Vu0::Scalar(-clamped));
        f32 distSq = Vu0::ToFloat(Vu0::Dot(Vu0::Q(away), Vu0::Q(away)));
        if (distSq < bestDistSq) {
            bestFraction = clamped / length;
            bestDistSq = distSq;
            best = i;
        }
    }
    // The winner's point, fraction and direction.
    if (outSegment != 0) {
        *outSegment = best;
    }
    if (outFraction != 0) {
        *outFraction = bestFraction;
    }
    if (outPoint != 0) {
        Vu0::Q(*outPoint) = Vu0::MulXSum(Vu0::Q(points[best]), Vu0::Scalar(1.0f - bestFraction), Vu0::Q(points[best + 1]), Vu0::Scalar(bestFraction));
    }
    if (outDir != 0) {
        Vu0::Vec dir = Vu0::Sub(Vu0::Vec::Of(points[best + 1]), Vu0::Vec::Of(points[best]));
        *(Vu0::Vec*)outDir = dir;
        *(Vu0::Vec*)outDir = Vu0::NormalizeOr(dir, Vu0::Vec::Of(g_unitXVector));
    }
}

// The point at the fraction along the polyline nearest pos, walking from segment start backwards
// or forwards (wrapping when wrap is set), and the segment's unit direction (ProjectOntoPathCurveNearTime
// and ProjectOntoPathCurveNearLength call it). As in FindNearestPathCurveSegment, the vectors are
// Vu0::Vec values: the loop is then big enough at the loop pass that loop.c hoists only &toPos
// (its life is long enough) and leaves count - 2 and 0.0f in the loop, and the address is set
// before the loop's NOTE_INSN_LOOP_BEG, so sched2 interleaves it with the saves
// (docs/TOOLCHAIN.md, "Loops").
void WalkToNearestPathCurveSegment(Vec4* pos, void* anchor, s32 count, Vec4* points, s32 start, s32 wrap, Vec4* outPoint, Vec4* outDir, s32* outSegment, f32* outFraction)
{
    s32 segment = start;
    s32 steppedBack = 0;
    s32 steppedForward = 0;
    f32 fraction;
    Vec4 edge;
    // Step back while pos lies before the segment, forward while past its end, stopping at an
    // open end or on turning round.
    for (;;) {
        Vec4 toPos, edgeCopy;
        *(Vu0::Vec*)&toPos = Vu0::Sub(Vu0::Vec::Of(*pos), Vu0::Vec::Of(points[segment]));
        *(Vu0::Vec*)&edge = Vu0::Sub(Vu0::Vec::Of(points[segment + 1]), Vu0::Vec::Of(points[segment]));
        if (anchor != 0) {
            ConstrainVectorByAnchor((VectorConstraint*)anchor, &toPos, &toPos, 0);
            ConstrainVectorByAnchor((VectorConstraint*)anchor, &edge, &edge, 0);
        }
        Vu0::Vec edgeVec = Vu0::Vec::Of(edge);
        Vu0::Vec lengthVec = Vu0::Length(edgeVec);
        f32 length = Vu0::ToFloatMoved(lengthVec);
        Vu0::Vec unit;
        unit.q = Vu0::DivX(edgeVec.q, lengthVec.q);
        // How far along the segment pos projects.
        f32 along = Vu0::ToFloat(Vu0::Dot(unit, Vu0::Vec::Of(toPos)));
        *(Vu0::Vec*)&edgeCopy = edgeVec; // a stack slot retail writes and never reads
        *(Vu0::Vec*)&edge = unit;
        if (along < 0.0f) {
            // Before the segment's start: step back, unless just come forward or at an open end.
            if (steppedForward != 0) {
                fraction = 0.0f;
                break;
            }
            if (segment > 0) {
                segment--;
            } else if (wrap != 0) {
                segment = count - 2;
            } else {
                fraction = 0.0f;
                break;
            }
            steppedBack = 1;
            continue;
        }
        if (!(length < along)) {
            fraction = along / length;
            break;
        }
        // Past the segment's end: step forward, unless just come back or at an open end.
        if (steppedBack != 0) {
            fraction = 1.0f;
            break;
        }
        if (segment < count - 2) {
            segment++;
        } else if (wrap != 0) {
            segment = 0;
        } else {
            fraction = 1.0f;
            break;
        }
        steppedForward = 1;
    }
    // The point, fraction and direction found.
    if (outSegment != 0) {
        *outSegment = segment;
    }
    if (outFraction != 0) {
        *outFraction = fraction;
    }
    if (outPoint != 0) {
        Vu0::Q(*outPoint) = Vu0::MulXSum(Vu0::Q(points[segment]), Vu0::Scalar(1.0f - fraction), Vu0::Q(points[segment + 1]), Vu0::Scalar(fraction));
    }
    if (outDir != 0) {
        Vu0::Vec dir = Vu0::Sub(Vu0::Vec::Of(points[segment + 1]), Vu0::Vec::Of(points[segment]));
        *(Vu0::Vec*)outDir = dir;
        *(Vu0::Vec*)outDir = Vu0::NormalizeOr(dir, Vu0::Vec::Of(g_unitXVector));
    }
}

// Transforms count points in place as positions (w = 1) by the matrix that takes the frame from
// into that of the object to (TransformMatrixByObject); TransformPathCurvePoints calls it.
void TransformPointArray(s32 count, Quad16* points, void* from, void* to)
{
    Quad16 matrix[4];
    Quad16 transformed;

    TransformMatrixByObject((u8*)to, from, matrix);
    for (s32 i = 0; i < count; i++) {
        TransformByMatrixWithW(matrix, (Vec4*)points, 1.0f, (Vec4*)&transformed);
        *points = transformed;
        points++;
    }
}

// Allocates a path curve of the kind given (a polyline or a spline) with its method table; any
// other kind gives null. The loaders of the objects that keep a curve call it with the kind the
// level stream gives.
PathCurve* CreatePathCurve(s32 kind)
{
    PathCurve* curve;
    switch (kind) {
    case PATH_CURVE_KIND_POLYLINE:
        curve = (PathCurve*)AllocateZeroedFrontMemory(sizeof(PathCurve));
        curve->vt = (const PathCurveVt*)g_pathCurveKind0Methods;
        break;
    case PATH_CURVE_KIND_SPLINE:
        curve = (PathCurve*)AllocateZeroedFrontMemory(sizeof(SplinePathCurve));
        curve->vt = (const PathCurveVt*)g_pathCurveKind1Methods;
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

// The curve's last key time (slot 7).
f32 GetPathCurveEndTime(PathCurve* self)
{
    return self->times[self->count - 1];
}

// The curve's total length, the last entry of the length table (slot 8).
f32 GetPathCurveEndLength(PathCurve* self)
{
    return self->lengths[self->count - 1];
}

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
    step = (self->times[1] - firstTime) * PATH_CURVE_SEARCH_STEP_FRACTION;
    // A wrapping curve searches without bounds; an open one between its first and last keys.
    FindLocalMinimum((MinimumFn)MeasurePathCurveDistance, &query, startTime, step, self->wrap ? -PATH_CURVE_FAR : firstTime, self->wrap ? PATH_CURVE_FAR : self->times[self->count - 1], (f32*)&result, 0);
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
    return (times[1] - times[0]) * PATH_CURVE_SEARCH_STEP_FRACTION;
}

// Reads a polyline path from the stream (slot 0): the wrap flag, the point count, and each point's
// time and position; then calls the curve's slot 9, which fills the lengths.
void ReadPathCurve(PathCurve* self, BufferedStream* src)
{
    self->wrap = ReadBufferedU8(src);
    s32 count = ReadBufferedU8(src);
    self->count = count;
    self->times = (f32*)AllocateFrontMemory(count * sizeof(f32));
    self->lengths = (f32*)AllocateFrontMemory(self->count * sizeof(f32));
    self->points = AllocateFrontMemory(self->count * sizeof(Vec4));
    for (s32 i = 0; i < self->count; i++) {
        self->times[i] = ReadBufferedFloat(src);
        ReadBufferedVector3(src, &((Vec4*)self->points)[i]);
    }
    f32 (*fillLengths)(PathCurve*) = self->vt->fillLengths;
    if (fillLengths) fillLengths(self);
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

// Draws one segment of the path curve (slot 3) as a line from point idx to the next one (the
// first one, when wrap is set, for the last; otherwise nothing), with the points transformed by
// matrix, in the colour at color.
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
    TransformByMatrixWithW(matrix, &((const Vec4*)self->points)[idx], 1.0f, (Vec4*)&from);
    TransformByMatrixWithW(matrix, &((const Vec4*)self->points)[next], 1.0f, (Vec4*)&to);
    lineColor = *(U32P*)color;
    DrawProjectedLine((ClipPoint*)&from, (ClipPoint*)&to, (PackedColor*)&lineColor, camera, depthTest);
}

// Moves all the curve's points from one frame to another (slot 4, by TransformPointArray).
void TransformPathCurvePoints(PathCurve* self, Mat4A* from, Mat4A* to)
{
    TransformPointArray(self->count, (Quad16*)self->points, from, to);
}

// The arc length at the time given (slot 5), interpolating the length table linearly between keys.
f32 GetPathCurveLengthAtTime(PathCurve* self, f32 time)
{
    f32 offset, duration;
    s32 segment = FindPathCurveSegmentByTime(self, time, &offset, &duration);
    return INTERPOLATE_KEYS(self->lengths, segment, offset / duration);
}

// The time at which the curve has run the arc length given (slot 6), interpolating the time table
// linearly.
f32 GetPathCurveTimeAtLength(PathCurve* self, f32 length)
{
    f32 offset, span;
    s32 segment = FindPathCurveSegmentByLength(self, length, &offset, &span);
    return INTERPOLATE_KEYS(self->times, segment, offset / span);
}

// Fills the curve's length table from its points and gives back the total length.
f32 FillPathCurveLengths(PathCurve* self)
{
    return AccumulateSegmentLengths(self->count, self->points, self->lengths);
}

// Finds the point of the path curve nearest to pos (slot 10; outPos and outDir are those of
// FindNearestPathCurveSegment) and gives its time and its length along the curve, interpolated
// between the segment's two keys.
void FindPathCurveNearestPoint(PathCurve* self, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    SegmentFraction nearest;
    FindNearestPathCurveSegment(pos, anchor, self->count, (Vec4*)self->points, outPos, outDir, &nearest.idx, &nearest.t);
    if (outLength) {
        *outLength = INTERPOLATE_KEYS(self->lengths, nearest.idx, nearest.t);
    }
    if (outTime) {
        *outTime = INTERPOLATE_KEYS(self->times, nearest.idx, nearest.t);
    }
}

// Finds the point of the path curve nearest to pos, looking from the segment of the time given
// outwards (slot 11), and gives its position and direction and its time and length along the
// curve, interpolated between the two keys of the segment found.
void ProjectOntoPathCurveNearTime(PathCurve* self, f32 time, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    s32 start = FindPathCurveSegment(time, self->count, self->times, self->wrap, 0, 0);
    s32 segment;
    f32 fraction;
    WalkToNearestPathCurveSegment(pos, anchor, self->count, (Vec4*)self->points, start, self->wrap, outPos, outDir, &segment, &fraction);
    if (outLength) *outLength = INTERPOLATE_KEYS(self->lengths, segment, fraction);
    if (outTime) *outTime = INTERPOLATE_KEYS(self->times, segment, fraction);
}

// The same as ProjectOntoPathCurveNearTime, but the starting segment is the one at an arc length
// along the curve rather than at a time (slot 12).
void ProjectOntoPathCurveNearLength(PathCurve* self, f32 length, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    s32 start = FindPathCurveSegment(length, self->count, self->lengths, self->wrap, 0, 0);
    s32 segment;
    f32 fraction;
    WalkToNearestPathCurveSegment(pos, anchor, self->count, (Vec4*)self->points, start, self->wrap, outPos, outDir, &segment, &fraction);
    if (outLength) *outLength = INTERPOLATE_KEYS(self->lengths, segment, fraction);
    if (outTime) *outTime = INTERPOLATE_KEYS(self->times, segment, fraction);
}

// Reads a spline path from the stream (kind 1's slot 0): the wrap flag, the point count, and for
// each point its time, position, in tangent and out tangent. Calls the curve's slot 9 (which
// fills the lengths) and resets the segment cache.
void ReadSplinePathCurve(SplinePathCurve* self, BufferedStream* src)
{
    self->wrap = ReadBufferedU8(src);
    s32 count = ReadBufferedU8(src);
    self->count = count;
    self->times = (f32*)AllocateFrontMemory(count * sizeof(f32));
    self->lengths = (f32*)AllocateFrontMemory(self->count * sizeof(f32));
    self->points = AllocateFrontMemory(self->count * sizeof(Vec4));
    self->inTan = AllocateFrontMemory(self->count * sizeof(Vec4));
    self->outTan = AllocateFrontMemory(self->count * sizeof(Vec4));
    for (s32 i = 0; i < self->count; i++) {
        self->times[i] = ReadBufferedFloat(src);
        ReadBufferedVector3(src, &((Vec4*)self->points)[i]);
        ReadBufferedVector3(src, &((Vec4*)self->inTan)[i]);
        ReadBufferedVector3(src, &((Vec4*)self->outTan)[i]);
    }
    f32 (*fillLengths)(PathCurve*) = self->vt->fillLengths;
    if (fillLengths) fillLengths(self);
    ResetSplineSegmentCache(self);
}

// Forgets which segment the spline has sampled, so the next SampleSplineSegment samples again.
void ResetSplineSegmentCache(SplinePathCurve* self)
{
    self->sampledSegment = -1;
}

// Samples a segment of the spline at SPLINE_SEGMENT_SAMPLE_COUNT points into its cache and totals
// their lengths, unless that segment is already the cached one (GetSplineTimeAtLength calls it).
void SampleSplineSegment(SplinePathCurve* self, s32 segment)
{
    if (segment != self->sampledSegment) {
        f32 duration = self->times[segment + 1] - self->times[segment];
        const Vec4* points = (const Vec4*)self->points;
        SampleCurvePoints(duration, &points[segment], &((const Vec4*)self->outTan)[segment], &points[segment + 1], &((const Vec4*)self->inTan)[segment + 1], SPLINE_SEGMENT_SAMPLE_COUNT, (CurvePoint*)self->samples, 0.0f, duration);
        AccumulateSegmentLengths(SPLINE_SEGMENT_SAMPLE_COUNT, self->samples, self->sampleLengths);
        self->sampledSegment = segment;
    }
}

// Evaluates the spline path at the time given (kind 1's slot 1): finds its segment, evaluates the
// Hermite segment between its points and tangents (outputs to pos), and writes the normalised
// direction (the x axis if zero) to dir if given.
void SampleSplinePathAtTime(SplinePathCurve* self, f32 time, Vec4* pos, Vec4* dir)
{
    f32 offset;
    f32 duration;
    s32 segment = FindPathCurveSegmentByTime(self, time, &offset, &duration);
    const Vec4* points = (const Vec4*)self->points;
    EvaluateHermiteVectorSegment(duration, offset, 1.0f, &points[segment], &((const Vec4*)self->outTan)[segment], &points[segment + 1], &((const Vec4*)self->inTan)[segment + 1], pos, dir, 0);
    if (dir) {
        u128 direction = Vu0::Q(*dir);
        u128 fallback = Vu0::Q(g_unitXVector);
        Vu0::Q(*dir) = Vu0::NormalizeOrMoved(direction, fallback);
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

// Draws the segment from key idx to the next (kind 1's slot 3) as a curve through matrix: its two
// points and their tangents, drawn in the colour at colorPtr. The last key starts no segment.
void DrawSplinePathSegment(SplinePathCurve* self, s32 idx, Quad16* matrix, u8* camera, void* colorPtr)
{
    Vec4 from;
    Vec4 to;
    Vec4 outTangent;
    Vec4 inTangent;
    if (idx != self->count - 1) {
        s32 next = idx + 1;
        f32 duration = self->times[next] - self->times[idx];
        Vu0::Q(from) = Vu0::Transform(*matrix, Vu0::Q(((Vec4*)self->points)[idx]), 1.0f);
        Vu0::Q(to) = Vu0::Transform(*matrix, Vu0::Q(((Vec4*)self->points)[idx + 1]), 1.0f);
        Vu0::Q(outTangent) = Vu0::Rotate(*matrix, Vu0::Q(((Vec4*)self->outTan)[idx]));
        Vu0::Q(inTangent) = Vu0::Rotate(*matrix, Vu0::Q(((Vec4*)self->inTan)[idx + 1]));
        U32P color = *(U32P*)colorPtr;
        DrawProjectedCurve(&from, &outTangent, &to, &inTangent, &color, camera, 1, duration);
    }
}

// Moves every point of the spline path from one frame to another by the matrix between them
// (kind 1's slot 4), rotating the tangents too, and resets the segment cache.
void TransformSplinePathPoints(SplinePathCurve* self, Mat4A* from, Mat4A* to)
{
    Vec4 matrix[4];
    s32 i;
    TransformMatrixByObject((u8*)to, from, (Quad16*)matrix);
    Mat3* rotation = (Mat3*)matrix;
    for (i = 0; i < self->count; i++) {
        Vec4* point = &((Vec4*)self->points)[i];
        TransformByMatrixWithW((const Quad16*)matrix, point, 1.0f, point);
        Vu0::Q(((Vec4*)self->inTan)[i]) = Vu0::Rotate(*rotation, Vu0::Q(((Vec4*)self->inTan)[i]));
        Vu0::Q(((Vec4*)self->outTan)[i]) = Vu0::Rotate(*rotation, Vu0::Q(((Vec4*)self->outTan)[i]));
    }
    ResetSplineSegmentCache(self);
}

// The arc length of the spline up to the time given (kind 1's slot 5): the table's value at the
// segment start plus the part of the segment before the time.
f32 GetSplineLengthAtTime(SplinePathCurve* self, f32 time)
{
    f32 offset, duration;
    s32 segment = FindPathCurveSegmentByTime(self, time, &offset, &duration);
    const Vec4* points = (const Vec4*)self->points;
    f32 partial = MeasureCurveSegmentLength(&points[segment], &((const Vec4*)self->outTan)[segment],
                                            &points[segment + 1], &((const Vec4*)self->inTan)[segment + 1], duration, offset);
    return partial + self->lengths[segment];
}

// The curve time at which the spline has run the given arc length (kind 1's slot 6): finds the
// segment, samples it (SampleSplineSegment) and interpolates inside the sampled lengths, the
// samples being evenly spaced in time.
f32 GetSplineTimeAtLength(SplinePathCurve* self, f32 length)
{
    f32 lengthIntoSegment, offset, span;
    s32 segment = FindPathCurveSegmentByLength(self, length, &lengthIntoSegment, 0);
    SampleSplineSegment(self, segment);
    s32 sample = FindPathCurveSegment(lengthIntoSegment, SPLINE_SEGMENT_SAMPLE_COUNT, self->sampleLengths, 0, &offset, &span);
    f32 fraction = offset / span;
    f32 segmentFraction = ((f32)sample + fraction) * SPLINE_SAMPLE_SPACING;
    return INTERPOLATE_KEYS(self->times, segment, segmentFraction);
}

// Fills the spline's cumulative length table (kind 1's slot 9): the length of each Hermite segment
// (between consecutive points, with their tangents, over the segment's time span) added to the last.
void FillSplinePathLengths(SplinePathCurve* self)
{
    self->lengths[0] = 0.0f;
    s32 segmentCount = self->count - 1;
    for (s32 i = 0; i < segmentCount; i++) {
        f32 duration = self->times[i + 1] - self->times[i];
        const Vec4* points = (const Vec4*)self->points;
        f32 segmentLength = MeasureCurveSegmentLength(&points[i], &((const Vec4*)self->outTan)[i],
                                                      &points[i + 1], &((const Vec4*)self->inTan)[i + 1], duration, duration);
        self->lengths[i + 1] = self->lengths[i] + segmentLength;
    }
}

// Finds the point of the spline path nearest to pos (kind 1's slot 10): first the control point
// with the smallest squared distance (optionally with the difference constrained by an anchor),
// then the nearest time is refined from that point's time with FindSplinePathNearestTime. The
// outputs are those of that function.
void FindSplinePathNearestPoint(SplinePathCurve* self, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    Vec4 diff;
    s32 best = -1;
    f32 bestDist = PATH_CURVE_FAR;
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
    step = (self->times[1] - firstTime) * PATH_CURVE_SEARCH_STEP_FRACTION;
    // A wrapping curve searches without bounds; an open one between its first and last keys.
    FindLocalMinimum((MinimumFn)MeasureSplinePathDistance, &query, startTime, step, self->wrap ? -PATH_CURVE_FAR : firstTime, self->wrap ? PATH_CURVE_FAR : self->times[self->count - 1], (f32*)&result, 0);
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

// Kind 1's slot 12: calls slot 11 of the curve's table (if it has one) with the time of the length
// given (slot 6) and the six other arguments passed on unchanged.
void ProjectOntoSplinePathNearLength(SplinePathCurve* self, f32 length, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    f32 time = self->vt->timeAtLength(self, length);
    SplineSlot11Fn fn = (SplineSlot11Fn)self->vt->findNearestNearTime;
    if (fn != 0) {
        fn(self, pos, time, anchor, outPos, outDir, outTime, outLength);
    }
}
