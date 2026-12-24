// SPDX-License-Identifier: CC0-1.0
// Path curves: a list of keyed points in the level that things follow or are placed along (rails,
// climbables, sneak curves, paths, camera curves). A curve is sampled by time or by arc length. There are
// two kinds, made by CreatePathCurve and read from the level stream by their read method: the polyline,
// which is the base, and the spline, which keeps tangents at its keys as well.
#ifndef PATH_CURVE_H
#define PATH_CURVE_H

#include "common.h"
#include "placed_object.h"   // Vec4

struct PathCurve;
struct BufferedStream;
struct Mat4A;
struct Camera;
struct Rgba;
struct VectorConstraint;   // collider.h

// The kinds CreatePathCurve makes, as the level stream numbers them.
enum PathCurveKind {
    PATH_CURVE_KIND_NONE = -1,      // in the stream: no curve
    PATH_CURVE_KIND_POLYLINE = 0,   // PathCurve: straight segments between the keys
    PATH_CURVE_KIND_SPLINE = 1,     // SplinePathCurve: Hermite segments with in and out tangents
};

// The points SampleSplineSegment samples one spline segment at.
#define SPLINE_SEGMENT_SAMPLE_COUNT 20

// The types of the methods. `at` is a time or an arc length, by the method.
typedef void (*PathCurveFn)(PathCurve* self);
typedef void (*PathCurveReadFn)(PathCurve* self, BufferedStream* stream);
typedef void (*PathCurveSampleFn)(PathCurve* self, f32 at, Vec4* outPos, Vec4* outDir);
typedef void (*PathCurveDrawFn)(PathCurve* self, s32 idx, Mat4A* matrix, Camera* camera, const Rgba* color,
                                s32 depthTest);
typedef void (*PathCurveTransformFn)(PathCurve* self, Mat4A* from, Mat4A* to);
typedef f32 (*PathCurveConvertFn)(PathCurve* self, f32 at);
typedef f32 (*PathCurveEndFn)(PathCurve* self);
typedef void (*PathCurveNearestFn)(PathCurve* self, Vec4* pos, VectorConstraint* anchor, Vec4* outPos,
                                   Vec4* outDir, f32* outTime, f32* outLength);
typedef void (*PathCurveNearestNearFn)(PathCurve* self, Vec4* pos, f32 at, VectorConstraint* anchor,
                                       Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength);

// The method table. The findNearest methods find the point of the curve nearest pos, the difference from
// pos constrained by anchor when there is one, and write its position, direction, time and arc length, each
// optional. findNearestPoint looks along the whole curve, the other two outward from a time or an arc length.
struct PathCurveVt {
    PathCurveReadFn read;
    PathCurveSampleFn sampleAtTime;
    PathCurveSampleFn sampleAtLength;
    PathCurveDrawFn drawSegment;                // the spline always tests depth
    PathCurveTransformFn transformPoints;
    PathCurveConvertFn lengthAtTime;
    PathCurveConvertFn timeAtLength;
    PathCurveEndFn endTime;
    PathCurveEndFn endLength;
    PathCurveFn fillLengths;                    // called once the keys are read
    PathCurveNearestFn findNearestPoint;
    PathCurveNearestNearFn findNearestNearTime;
    PathCurveNearestNearFn findNearestNearLength;
    void* reserved;                             // unused
};

// The polyline, and the base of the spline.
struct PathCurve {
    const PathCurveVt* vt;
    s32 kind;               // a PathCurveKind
    s32 wrap;               // set, the curve is closed: times and lengths past an end wrap round
    s32 count;              // the number of keys
    f32* times;             // each key's time, ascending
    f32* lengths;           // the arc length at each key
    Vec4* points;
};

// Calls of the reading, sampling and searching methods. When the curve's kind lacks the method the call does nothing
// and leaves the outputs alone. These are macros: give a plain variable or field as curve, which is evaluated up to
// three times.
#define READ_CURVE(curve, stream) ((curve)->vt->read ? (curve)->vt->read((curve), (stream)) : (void)0)
#define SAMPLE_CURVE_AT_TIME(curve, time, outPos, outDir) \
    ((curve)->vt->sampleAtTime ? (curve)->vt->sampleAtTime((curve), (time), (outPos), (outDir)) : (void)0)
#define SAMPLE_CURVE_AT_LENGTH(curve, length, outPos, outDir) \
    ((curve)->vt->sampleAtLength ? (curve)->vt->sampleAtLength((curve), (length), (outPos), (outDir)) : (void)0)
#define FIND_NEAREST_CURVE_POINT(curve, pos, anchor, outPos, outDir, outTime, outLength) \
    ((curve)->vt->findNearestPoint \
     ? (curve)->vt->findNearestPoint((curve), (pos), (anchor), (outPos), (outDir), (outTime), (outLength)) \
     : (void)0)
#define FIND_NEAREST_CURVE_POINT_NEAR_TIME(curve, pos, time, anchor, outPos, outDir, outTime, outLength) \
    ((curve)->vt->findNearestNearTime \
     ? (curve)->vt->findNearestNearTime((curve), (pos), (time), (anchor), (outPos), (outDir), (outTime), (outLength)) \
     : (void)0)
#define FIND_NEAREST_CURVE_POINT_NEAR_LENGTH(curve, pos, length, anchor, outPos, outDir, outTime, outLength) \
    ((curve)->vt->findNearestNearLength \
     ? (curve)->vt->findNearestNearLength((curve), (pos), (length), (anchor), (outPos), (outDir), (outTime), (outLength)) \
     : (void)0)

// The spline. Finding a time by arc length samples the segment concerned, and the samples of the last one
// are kept.
struct SplinePathCurve : PathCurve {
    Vec4* inTan;            // each key's tangent on arriving
    Vec4* outTan;           // and on leaving
    Vec4 samples[SPLINE_SEGMENT_SAMPLE_COUNT];
    f32 sampleLengths[SPLINE_SEGMENT_SAMPLE_COUNT]; // the running length at each sample
    s32 sampledSegment;     // the segment the samples are of, or -1
};

typedef char check_PathCurve[sizeof(PathCurve) == 0x1C ? 1 : -1];
typedef char check_SplinePathCurve[sizeof(SplinePathCurve) == 0x1D0 ? 1 : -1];

#endif
