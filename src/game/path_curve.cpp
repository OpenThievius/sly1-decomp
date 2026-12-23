// SPDX-License-Identifier: CC0-1.0
// Path curves (path_curve.h): the polyline and spline kinds with their methods, and the key table and
// polyline helpers under them.
#include "common.h"
#include "functions/math_helpers.h"
#include "vu0.h"
#include "path_curve.h"
#include "shapes.h"
#include "placed_object.h"
#include "functions/buffered_stream.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/curve_segment.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/path_curve.h"
#include "functions/world.h"
#include "functions/class_descriptors.h"
#include "functions/global_tables.h"
#include "math_constants.h"

// What FindLocalMinimum passes MeasurePathCurveDistanceToSegment: the curve, and the segment to come nearest to.
struct NearestToSegmentQuery {
    PathCurve* curve;
    Vec4* segStart;
    Vec4* segEnd;
};

// What it passes MeasurePathCurveDistanceToPoint: the curve, the point to come nearest to, and the constraint
// on the difference, or null.
struct NearestToPointQuery {
    PathCurve* curve;
    Vec4* point;
    VectorConstraint* anchor;
};

// The searches along a curve step by this fraction of its first key interval.
#define PATH_CURVE_SEARCH_STEP_FRACTION 0.1f
// The fraction of a spline segment between two of its samples: 1 / (SPLINE_SEGMENT_SAMPLE_COUNT - 1).
#define SPLINE_SAMPLE_SPACING 0.05263158f

// The value fraction of the way through segment of a key table (times or arc lengths).
#define INTERPOLATE_KEYS(keys, segment, fraction) \
    ((1.0f - (fraction)) * (keys)[segment] + (fraction) * (keys)[(segment) + 1])

// The length of the polyline through count points; with lengths, also the running length at each point.
f32 MeasurePolylineLength(s32 count, Vec4* points, f32* lengths)
{
    Vec4 step;
    f32 total = 0.0f;
    if (lengths) {
        lengths[0] = total;
    }
    for (s32 i = 1; i < count; i++) {
        Vu0::Q(step) = Vu0::Sub(Vu0::Q(points[i]), Vu0::Q(points[i - 1]));
        total += Vu0::ToFloat(Vu0::Length(Vu0::Q(step)));
        if (lengths) {
            lengths[i] = total;
        }
    }
    return total;
}

// Brings a key (a time or an arc length) into the range of a table by whole spans of it when wrap is set.
f32 WrapCurveKey(s32 count, f32* keys, s32 wrap, f32 key)
{
    if (wrap == 0) {
        return key;
    }
    f32 lo = keys[0];
    f32 hi = keys[count - 1];
    f32 span = hi - lo;
    while (key < lo) {
        key += span;
    }
    while (hi < key) {
        key -= span;
    }
    return key;
}

// The segment of a key table (times or arc lengths) that holds key, wrapped or kept to the end segments;
// outOffset takes how far key lies into the segment and outSpan the segment's extent, each when given.
s32 FindPathCurveSegment(f32 key, s32 count, f32* keys, s32 wrap, f32* outOffset, f32* outSpan)
{
    f32 wrapped = WrapCurveKey(count, keys, wrap, key);
    // The first key past it, or the last one, ends the segment.
    s32 segment = 1;
    while (segment < count && !(wrapped < keys[segment])) {
        segment++;
    }
    if (segment >= count) {
        segment--;
    }
    segment--;
    if (outOffset) {
        *outOffset = wrapped - keys[segment];
    }
    if (outSpan) {
        *outSpan = keys[segment + 1] - keys[segment];
    }
    return segment;
}

// The point of a polyline at key, and the unit direction of its segment there (the x axis for a segment of
// no length), each when given.
void InterpolatePolyline(f32 key, s32 count, Vec4* points, f32* keys, s32 wrap, Vec4* outPos, Vec4* outDir)
{
    f32 offset;
    f32 span;
    s32 segment = FindPathCurveSegment(key, count, keys, wrap, &offset, &span);
    f32 fraction = offset / span;
    if (outPos) {
        Vu0::Q(*outPos) = Vu0::MulXSum(Vu0::Q(points[segment]), Vu0::Scalar(1.0f - fraction),
                                       Vu0::Q(points[segment + 1]), Vu0::Scalar(fraction));
    }
    if (outDir) {
        Vu0::Vec delta = Vu0::Sub(Vu0::Vec::Of(points[segment + 1]), Vu0::Vec::Of(points[segment]));
        Vu0::Q(*outDir) = delta.q;
        Vu0::Q(*outDir) = Vu0::NormalizeOr(delta, Vu0::Vec::Of(g_unitXVector)).q;
    }
}

// Makes v unit length in place; returns its length.
static inline f32 NormalizeInPlace(Vec4& v)
{
    Vec4 original = v;
    Vu0::Vec lengthVec = Vu0::Length(Vu0::Vec::Of(original));
    f32 length = Vu0::ToFpuFloat(lengthVec);
    Vu0::Q(v) = Vu0::DivX(Vu0::Vec::Of(original).q, lengthVec.q);
    return length;
}

// The point of a polyline nearest pos: its segment, the fraction along it, the point and the unit
// direction, each when given. An anchor constrains the differences the distances are measured from.
void FindNearestPolylineSegment(Vec4* pos, VectorConstraint* anchor, s32 count, Vec4* points, Vec4* outPoint,
                                Vec4* outDir, s32* outSegment, f32* outFraction)
{
    s32 best = -1;
    f32 bestFraction = -1.0f;
    f32 bestDistSq = F32_MAX;
    s32 segmentCount = count - 1;
    for (s32 i = 0; i < segmentCount; i++) {
        Vec4 toPos, away, segment;
        Vu0::Q(toPos) = Vu0::Sub(Vu0::Q(*pos), Vu0::Q(points[i]));
        Vu0::Q(segment) = Vu0::Sub(Vu0::Q(points[i + 1]), Vu0::Q(points[i]));
        if (anchor) {
            ConstrainVectorByAnchor(anchor, &toPos, &toPos, NULL);
            ConstrainVectorByAnchor(anchor, &segment, &segment, NULL);
        }
        f32 length = NormalizeInPlace(segment);
        // How far along the segment pos projects, kept within its ends.
        f32 along = Vu0::ToFloat(Vu0::Dot(Vu0::Q(segment), Vu0::Q(toPos)));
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
    if (outSegment) {
        *outSegment = best;
    }
    if (outFraction) {
        *outFraction = bestFraction;
    }
    if (outPoint) {
        Vu0::Q(*outPoint) = Vu0::MulXSum(Vu0::Q(points[best]), Vu0::Scalar(1.0f - bestFraction),
                                         Vu0::Q(points[best + 1]), Vu0::Scalar(bestFraction));
    }
    if (outDir) {
        Vu0::Vec dir = Vu0::Sub(Vu0::Vec::Of(points[best + 1]), Vu0::Vec::Of(points[best]));
        Vu0::Q(*outDir) = dir.q;
        Vu0::Q(*outDir) = Vu0::NormalizeOr(dir, Vu0::Vec::Of(g_unitXVector)).q;
    }
}

// The same, walking from segment start backward or forward (round the ends when wrap is set) until pos no
// longer lies beyond the segment.
void WalkToNearestPolylineSegment(Vec4* pos, VectorConstraint* anchor, s32 count, Vec4* points, s32 start,
                                  s32 wrap, Vec4* outPoint, Vec4* outDir, s32* outSegment, f32* outFraction)
{
    s32 segment = start;
    s32 steppedBack = 0;
    s32 steppedForward = 0;
    f32 fraction;
    Vec4 edge;
    for (;;) {
        Vec4 toPos;
        *(Vu0::Vec*)&toPos = Vu0::Sub(Vu0::Vec::Of(*pos), Vu0::Vec::Of(points[segment]));
        Vu0::Q(edge) = Vu0::Sub(Vu0::Vec::Of(points[segment + 1]), Vu0::Vec::Of(points[segment])).q;
        if (anchor) {
            ConstrainVectorByAnchor(anchor, &toPos, &toPos, NULL);
            ConstrainVectorByAnchor(anchor, &edge, &edge, NULL);
        }
        f32 length = NormalizeInPlace(edge);
        // How far along the segment pos projects.
        f32 along = Vu0::ToFloat(Vu0::Dot(Vu0::Q(edge), Vu0::Q(toPos)));
        if (along < 0.0f) {
            // Before the segment: step back, unless that would turn round or leave an open end.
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
        // Past the segment: step forward, likewise.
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
    if (outSegment) {
        *outSegment = segment;
    }
    if (outFraction) {
        *outFraction = fraction;
    }
    if (outPoint) {
        Vu0::Q(*outPoint) = Vu0::MulXSum(Vu0::Q(points[segment]), Vu0::Scalar(1.0f - fraction),
                                         Vu0::Q(points[segment + 1]), Vu0::Scalar(fraction));
    }
    if (outDir) {
        Vu0::Vec dir = Vu0::Sub(Vu0::Vec::Of(points[segment + 1]), Vu0::Vec::Of(points[segment]));
        Vu0::Q(*outDir) = dir.q;
        Vu0::Q(*outDir) = Vu0::NormalizeOr(dir, Vu0::Vec::Of(g_unitXVector)).q;
    }
}

// Moves points in place from the frame `from` to the frame `to`.
void TransformPointsBetweenFrames(s32 count, Vec4* points, Mat4A* from, Mat4A* to)
{
    Mat4A matrix;
    Vec4 transformed;

    MultiplyInverseFrameByMatrix(to, from, &matrix);
    for (s32 i = 0; i < count; i++) {
        TransformByMatrixWithW(&matrix, &points[i], 1.0f, &transformed);
        points[i] = transformed;
    }
}

// Allocates a path curve of a PathCurveKind with its method table; null for any other kind.
PathCurve* CreatePathCurve(s32 kind)
{
    PathCurve* curve;
    switch (kind) {
    case PATH_CURVE_KIND_POLYLINE:
        curve = (PathCurve*)AllocateZeroedFrontMemory(sizeof(PathCurve));
        curve->vt = &g_polylinePathCurveMethods;
        break;
    case PATH_CURVE_KIND_SPLINE:
        curve = (PathCurve*)AllocateZeroedFrontMemory(sizeof(SplinePathCurve));
        curve->vt = &g_splinePathCurveMethods;
        break;
    default:
        curve = NULL;
        break;
    }
    if (curve) {
        curve->kind = kind;
    }
    return curve;
}

// The base table's methods, which both kinds override.
f32 GetBaseCurveLengthAtTime(PathCurve* self, f32 time)
{
    return 0.0f;
}

f32 GetBaseCurveTimeAtLength(PathCurve* self, f32 length)
{
    return 0.0f;
}

// The segment that holds a time, how far into it the time lies and its duration.
s32 FindPathCurveSegmentByTime(PathCurve* self, f32 time, f32* offset, f32* duration)
{
    return FindPathCurveSegment(time, self->count, self->times, self->wrap, offset, duration);
}

// The segment that holds an arc length, how far into it the length lies and its own length.
s32 FindPathCurveSegmentByLength(PathCurve* self, f32 length, f32* offset, f32* span)
{
    return FindPathCurveSegment(length, self->count, self->lengths, self->wrap, offset, span);
}

// FindLocalMinimum's function for a NearestToPointQuery: the squared distance from the curve at a time to
// the point, the difference constrained by the anchor when there is one.
f32 MeasurePathCurveDistanceToPoint(void* context, f32 time)
{
    NearestToPointQuery* query = (NearestToPointQuery*)context;
    Vec4 sample;
    Vec4 diff;
    if (query->curve->vt->sampleAtTime) {
        query->curve->vt->sampleAtTime(query->curve, time, &sample, NULL);
    }
    if (query->anchor) {
        Vu0::Q(diff) = Vu0::Sub(Vu0::Q(sample), Vu0::Q(*query->point));
        ConstrainVectorByAnchor(query->anchor, &diff, &diff, NULL);
        return Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(diff), Vu0::Q(diff)));
    }
    u128 diffQ = Vu0::Sub(Vu0::Q(sample), Vu0::Q(*query->point));
    return Vu0::ToFpuFloat(Vu0::Dot(diffQ, diffQ));
}

// The curve's last time.
f32 GetPathCurveEndTime(PathCurve* self)
{
    return self->times[self->count - 1];
}

// The curve's whole length.
f32 GetPathCurveEndLength(PathCurve* self)
{
    return self->lengths[self->count - 1];
}

// FindLocalMinimum's function for a NearestToSegmentQuery: the distance from the curve at a time to the
// segment.
f32 MeasurePathCurveDistanceToSegment(void* context, f32 time)
{
    NearestToSegmentQuery* query = (NearestToSegmentQuery*)context;
    Vec4 sample;
    f32 segmentParam;
    f32 distance;
    if (query->curve->vt->sampleAtTime) {
        query->curve->vt->sampleAtTime(query->curve, time, &sample, NULL);
    }
    MeasurePointToSegment(&sample, query->segStart, query->segEnd, &segmentParam, &distance);
    return distance;
}

// The point of a curve nearest the segment from segStart to segEnd, by a local search from startTime: its
// position, direction, time and arc length, each when given.
void FindPathCurvePointNearestSegment(PathCurve* self, Vec4* segStart, Vec4* segEnd, Vec4* outPos, Vec4* outDir,
                                      f32* outTime, f32* outLength, f32 startTime)
{
    NearestToSegmentQuery query;
    f32 nearestTime;

    query.curve = self;
    query.segStart = segStart;
    query.segEnd = segEnd;
    f32 firstTime = self->times[0];
    // A wrapping curve searches without bounds; an open one between its first and last keys.
    FindLocalMinimum(MeasurePathCurveDistanceToSegment, &query, startTime,
                     (self->times[1] - firstTime) * PATH_CURVE_SEARCH_STEP_FRACTION,
                     self->wrap ? -F32_MAX : firstTime, self->wrap ? F32_MAX : self->times[self->count - 1],
                     &nearestTime, NULL);
    if ((outPos || outDir) && self->vt->sampleAtTime) {
        self->vt->sampleAtTime(self, nearestTime, outPos, outDir);
    }
    if (outTime) {
        *outTime = nearestTime;
    }
    if (outLength) {
        *outLength = self->vt->lengthAtTime(self, nearestTime);
    }
}

// The first step in time of a search along the curve.
f32 GetPathCurveSearchStep(PathCurve* self)
{
    f32* times = self->times;
    return (times[1] - times[0]) * PATH_CURVE_SEARCH_STEP_FRACTION;
}

// Reads the curve from the level stream: the wrap flag, the count, then each key's time and point.
void ReadPolyline(PathCurve* self, BufferedStream* src)
{
    self->wrap = ReadStreamU8(src);
    s32 count = ReadStreamU8(src);
    self->count = count;
    self->times = (f32*)AllocateFrontMemory(count * sizeof(f32));
    self->lengths = (f32*)AllocateFrontMemory(self->count * sizeof(f32));
    self->points = (Vec4*)AllocateFrontMemory(self->count * sizeof(Vec4));
    for (s32 i = 0; i < self->count; i++) {
        self->times[i] = ReadStreamFloat(src);
        ReadStreamVector3(src, &self->points[i]);
    }
    if (self->vt->fillLengths) {
        self->vt->fillLengths(self);
    }
}

// The point and unit direction at a time.
void SamplePolylineAtTime(PathCurve* self, f32 time, Vec4* outPos, Vec4* outDir)
{
    InterpolatePolyline(time, self->count, self->points, self->times, self->wrap, outPos, outDir);
}

// The point and unit direction at an arc length.
void SamplePolylineAtLength(PathCurve* self, f32 length, Vec4* outPos, Vec4* outDir)
{
    InterpolatePolyline(length, self->count, self->points, self->lengths, self->wrap, outPos, outDir);
}

// Draws the segment from key idx to the next as a line through matrix; the last key joins the first one on
// a wrapping curve and starts no segment otherwise.
void DrawPolylineSegment(PathCurve* self, s32 idx, Mat4A* matrix, Camera* camera, const Rgba* color, s32 depthTest)
{
    Vec4 from;
    Vec4 to;
    Rgba lineColor;
    s32 next;
    if (idx == self->count - 1) {
        if (self->wrap == 0) {
            return;
        }
        next = 0;
    } else {
        next = idx + 1;
    }
    TransformByMatrixWithW(matrix, &self->points[idx], 1.0f, &from);
    TransformByMatrixWithW(matrix, &self->points[next], 1.0f, &to);
    lineColor = *color;
    DrawProjectedLine(&from, &to, &lineColor, camera, depthTest);
}

// Moves the curve's points from one frame to another.
void TransformPolylinePoints(PathCurve* self, Mat4A* from, Mat4A* to)
{
    TransformPointsBetweenFrames(self->count, self->points, from, to);
}

// The arc length at a time.
f32 GetPolylineLengthAtTime(PathCurve* self, f32 time)
{
    f32 offset, duration;
    s32 segment = FindPathCurveSegmentByTime(self, time, &offset, &duration);
    return INTERPOLATE_KEYS(self->lengths, segment, offset / duration);
}

// The time at an arc length.
f32 GetPolylineTimeAtLength(PathCurve* self, f32 length)
{
    f32 offset, span;
    s32 segment = FindPathCurveSegmentByLength(self, length, &offset, &span);
    return INTERPOLATE_KEYS(self->times, segment, offset / span);
}

// Fills the arc length at each key.
void FillPolylineLengths(PathCurve* self)
{
    MeasurePolylineLength(self->count, self->points, self->lengths);
}

// The point of the curve nearest pos (FindNearestPolylineSegment), with its time and arc length.
void FindPolylineNearestPoint(PathCurve* self, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir,
                              f32* outTime, f32* outLength)
{
    s32 segment;
    f32 fraction;
    FindNearestPolylineSegment(pos, anchor, self->count, self->points, outPos, outDir, &segment, &fraction);
    if (outLength) {
        *outLength = INTERPOLATE_KEYS(self->lengths, segment, fraction);
    }
    if (outTime) {
        *outTime = INTERPOLATE_KEYS(self->times, segment, fraction);
    }
}

// The point of the curve nearest pos, looking outward from the segment that holds a time.
void FindPolylineNearestPointNearTime(PathCurve* self, Vec4* pos, f32 time, VectorConstraint* anchor,
                                      Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    s32 start = FindPathCurveSegment(time, self->count, self->times, self->wrap, NULL, NULL);
    s32 segment;
    f32 fraction;
    WalkToNearestPolylineSegment(pos, anchor, self->count, self->points, start, self->wrap, outPos, outDir, &segment, &fraction);
    if (outLength) {
        *outLength = INTERPOLATE_KEYS(self->lengths, segment, fraction);
    }
    if (outTime) {
        *outTime = INTERPOLATE_KEYS(self->times, segment, fraction);
    }
}

// The same from the segment that holds an arc length.
void FindPolylineNearestPointNearLength(PathCurve* self, Vec4* pos, f32 length, VectorConstraint* anchor,
                                        Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    s32 start = FindPathCurveSegment(length, self->count, self->lengths, self->wrap, NULL, NULL);
    s32 segment;
    f32 fraction;
    WalkToNearestPolylineSegment(pos, anchor, self->count, self->points, start, self->wrap, outPos, outDir, &segment, &fraction);
    if (outLength) {
        *outLength = INTERPOLATE_KEYS(self->lengths, segment, fraction);
    }
    if (outTime) {
        *outTime = INTERPOLATE_KEYS(self->times, segment, fraction);
    }
}

// Reads the spline from the level stream: the wrap flag, the count, then each key's time, point and in and
// out tangents.
void ReadSpline(SplinePathCurve* self, BufferedStream* src)
{
    self->wrap = ReadStreamU8(src);
    s32 count = ReadStreamU8(src);
    self->count = count;
    self->times = (f32*)AllocateFrontMemory(count * sizeof(f32));
    self->lengths = (f32*)AllocateFrontMemory(self->count * sizeof(f32));
    self->points = (Vec4*)AllocateFrontMemory(self->count * sizeof(Vec4));
    self->inTan = (Vec4*)AllocateFrontMemory(self->count * sizeof(Vec4));
    self->outTan = (Vec4*)AllocateFrontMemory(self->count * sizeof(Vec4));
    for (s32 i = 0; i < self->count; i++) {
        self->times[i] = ReadStreamFloat(src);
        ReadStreamVector3(src, &self->points[i]);
        ReadStreamVector3(src, &self->inTan[i]);
        ReadStreamVector3(src, &self->outTan[i]);
    }
    if (self->vt->fillLengths) {
        self->vt->fillLengths(self);
    }
    ResetSplineSegmentCache(self);
}

// Forgets the sampled segment.
void ResetSplineSegmentCache(SplinePathCurve* self)
{
    self->sampledSegment = -1;
}

// Samples a segment of the spline into the cache, unless it is the one there.
void SampleSplineSegment(SplinePathCurve* self, s32 segment)
{
    if (segment != self->sampledSegment) {
        f32 duration = self->times[segment + 1] - self->times[segment];
        const Vec4* points = self->points;
        SampleHermiteSegment(duration, &points[segment], &self->outTan[segment], &points[segment + 1],
                             &self->inTan[segment + 1], SPLINE_SEGMENT_SAMPLE_COUNT, self->samples, 0.0f,
                             duration);
        MeasurePolylineLength(SPLINE_SEGMENT_SAMPLE_COUNT, self->samples, self->sampleLengths);
        self->sampledSegment = segment;
    }
}

// The point and unit direction at a time.
void SampleSplineAtTime(SplinePathCurve* self, f32 time, Vec4* pos, Vec4* dir)
{
    f32 offset;
    f32 duration;
    s32 segment = FindPathCurveSegmentByTime(self, time, &offset, &duration);
    const Vec4* points = self->points;
    EvaluateHermiteVectorSegment(duration, offset, 1.0f, &points[segment], &self->outTan[segment],
                                 &points[segment + 1], &self->inTan[segment + 1], pos, dir, NULL);
    if (dir) {
        Vu0::Q(*dir) = Vu0::NormalizeOr(Vu0::Q(*dir), Vu0::Q(g_unitXVector));
    }
}

// The point and unit direction at an arc length.
void SampleSplineAtLength(SplinePathCurve* self, f32 length, Vec4* pos, Vec4* dir)
{
    f32 time = self->vt->timeAtLength(self, length);
    if (self->vt->sampleAtTime) {
        self->vt->sampleAtTime(self, time, pos, dir);
    }
}

// Draws the segment from key idx to the next as a curve through matrix; the last key starts no segment, not even
// on a wrapping spline.
void DrawSplineSegment(SplinePathCurve* self, s32 idx, Mat4A* matrix, Camera* camera, const Rgba* lineColor, s32 depthTest)
{
    Vec4 from;
    Vec4 to;
    Vec4 outTangent;
    Vec4 inTangent;
    if (idx != self->count - 1) {
        s32 next = idx + 1;
        f32 duration = self->times[next] - self->times[idx];
        Vu0::Q(from) = Vu0::Transform(*matrix, Vu0::Q(self->points[idx]), 1.0f);
        Vu0::Q(to) = Vu0::Transform(*matrix, Vu0::Q(self->points[idx + 1]), 1.0f);
        Vu0::Q(outTangent) = Vu0::Rotate(*matrix, Vu0::Q(self->outTan[idx]));
        Vu0::Q(inTangent) = Vu0::Rotate(*matrix, Vu0::Q(self->inTan[idx + 1]));
        Rgba color = *lineColor;
        DrawProjectedCurve(&from, &outTangent, &to, &inTangent, &color, camera, 1, duration);
    }
}

// Moves the spline's points and tangents from one frame to another.
void TransformSplinePoints(SplinePathCurve* self, Mat4A* from, Mat4A* to)
{
    Mat4A matrix;
    MultiplyInverseFrameByMatrix(to, from, &matrix);
    Mat3* rotation = (Mat3*)&matrix;
    for (s32 i = 0; i < self->count; i++) {
        Vec4* point = &self->points[i];
        TransformByMatrixWithW(&matrix, point, 1.0f, point);
        Vu0::Q(self->inTan[i]) = Vu0::Rotate(*rotation, Vu0::Q(self->inTan[i]));
        Vu0::Q(self->outTan[i]) = Vu0::Rotate(*rotation, Vu0::Q(self->outTan[i]));
    }
    ResetSplineSegmentCache(self);
}

// The arc length at a time: the length at the start of its segment and that of the part before the time.
f32 GetSplineLengthAtTime(SplinePathCurve* self, f32 time)
{
    f32 offset, duration;
    s32 segment = FindPathCurveSegmentByTime(self, time, &offset, &duration);
    const Vec4* points = self->points;
    f32 partial = MeasureHermiteSegmentLength(&points[segment], &self->outTan[segment],
                                            &points[segment + 1], &self->inTan[segment + 1], duration, offset);
    return partial + self->lengths[segment];
}

// The time at an arc length, interpolated between the samples of its segment, which are evenly spaced in
// time.
f32 GetSplineTimeAtLength(SplinePathCurve* self, f32 length)
{
    f32 lengthIntoSegment, offset, span;
    s32 segment = FindPathCurveSegmentByLength(self, length, &lengthIntoSegment, NULL);
    SampleSplineSegment(self, segment);
    s32 sample = FindPathCurveSegment(lengthIntoSegment, SPLINE_SEGMENT_SAMPLE_COUNT, self->sampleLengths, 0, &offset, &span);
    f32 fraction = offset / span;
    f32 segmentFraction = ((f32)sample + fraction) * SPLINE_SAMPLE_SPACING;
    return INTERPOLATE_KEYS(self->times, segment, segmentFraction);
}

// Fills the arc length at each key.
void FillSplineLengths(SplinePathCurve* self)
{
    self->lengths[0] = 0.0f;
    s32 segmentCount = self->count - 1;
    for (s32 i = 0; i < segmentCount; i++) {
        f32 duration = self->times[i + 1] - self->times[i];
        const Vec4* points = self->points;
        f32 segmentLength = MeasureHermiteSegmentLength(&points[i], &self->outTan[i],
                                                      &points[i + 1], &self->inTan[i + 1], duration, duration);
        self->lengths[i + 1] = self->lengths[i] + segmentLength;
    }
}

// The point of the spline nearest pos: a local search in time from the nearest key.
void FindSplineNearestPoint(SplinePathCurve* self, Vec4* pos, VectorConstraint* anchor, Vec4* outPos,
                            Vec4* outDir, f32* outTime, f32* outLength)
{
    Vec4 diff;
    s32 best = -1;
    f32 bestDist = F32_MAX;
    s32 i = self->count;
    while (--i >= 0) {
        f32 dist;
        if (anchor) {
            Vu0::Q(diff) = Vu0::Sub(Vu0::Q(*pos), Vu0::Q(self->points[i]));
            ConstrainVectorByAnchor(anchor, &diff, &diff, NULL);
            dist = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(diff), Vu0::Q(diff)));
        } else {
            u128 diffQ = Vu0::Sub(Vu0::Q(*pos), Vu0::Q(self->points[i]));
            dist = Vu0::ToFpuFloat(Vu0::Dot(diffQ, diffQ));
        }
        if (dist < bestDist) {
            bestDist = dist;
            best = i;
        }
    }
    FindSplineNearestPointNearTime(self, pos, self->times[best], anchor, outPos, outDir, outTime, outLength);
}

// The point of the spline nearest pos by a local search from startTime: its position, direction, time and
// arc length, each when given.
void FindSplineNearestPointNearTime(SplinePathCurve* self, Vec4* pos, f32 startTime, VectorConstraint* anchor,
                                    Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    NearestToPointQuery query;
    f32 nearestTime;

    query.curve = self;
    query.point = pos;
    query.anchor = anchor;
    f32 firstTime = self->times[0];
    // A wrapping curve searches without bounds; an open one between its first and last keys.
    FindLocalMinimum(MeasurePathCurveDistanceToPoint, &query, startTime,
                     (self->times[1] - firstTime) * PATH_CURVE_SEARCH_STEP_FRACTION,
                     self->wrap ? -F32_MAX : firstTime, self->wrap ? F32_MAX : self->times[self->count - 1],
                     &nearestTime, NULL);
    if ((outPos || outDir) && self->vt->sampleAtTime) {
        self->vt->sampleAtTime(self, nearestTime, outPos, outDir);
    }
    if (outTime) {
        *outTime = nearestTime;
    }
    if (outLength) {
        *outLength = self->vt->lengthAtTime(self, nearestTime);
    }
}

// The same from an arc length.
void FindSplineNearestPointNearLength(SplinePathCurve* self, Vec4* pos, f32 length, VectorConstraint* anchor,
                                      Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength)
{
    f32 time = self->vt->timeAtLength(self, length);
    if (self->vt->findNearestNearTime) {
        self->vt->findNearestNearTime(self, pos, time, anchor, outPos, outDir, outTime, outLength);
    }
}
