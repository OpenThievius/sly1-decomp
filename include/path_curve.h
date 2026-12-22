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
struct VectorConstraint;   // an axis and how a difference is constrained by it (collider.cpp)

// The kinds CreatePathCurve makes (the byte the level stream gives).
enum PathCurveKind {
    PATH_CURVE_KIND_POLYLINE = 0,   // PathCurve: straight segments between the keys
    PATH_CURVE_KIND_SPLINE = 1,     // SplinePathCurve: Hermite segments with in and out tangents
};

// The points SampleSplineSegment samples one spline segment at.
#define SPLINE_SEGMENT_SAMPLE_COUNT 20

// The method table. The findNearest methods give the point of the curve nearest pos, the difference from
// pos constrained by anchor when there is one: its position, direction, time and arc length, each when
// given. findNearestPoint looks along the whole curve, the other two outward from a time or an arc length.
struct PathCurveVt {
    void (*read)(PathCurve* self, BufferedStream* stream);
    void (*sampleAtTime)(PathCurve* self, f32 time, Vec4* outPos, Vec4* outDir);
    void (*sampleAtLength)(PathCurve* self, f32 length, Vec4* outPos, Vec4* outDir);
    // The spline always tests depth.
    void (*drawSegment)(PathCurve* self, s32 idx, Mat4A* matrix, Camera* camera, const Rgba* color, s32 depthTest);
    void (*transformPoints)(PathCurve* self, Mat4A* from, Mat4A* to);
    f32 (*lengthAtTime)(PathCurve* self, f32 time);
    f32 (*timeAtLength)(PathCurve* self, f32 length);
    f32 (*endTime)(PathCurve* self);
    f32 (*endLength)(PathCurve* self);
    void (*fillLengths)(PathCurve* self);       // called once the keys are read
    void (*findNearestPoint)(PathCurve* self, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir,
                             f32* outTime, f32* outLength);
    void (*findNearestNearTime)(PathCurve* self, Vec4* pos, f32 time, VectorConstraint* anchor, Vec4* outPos,
                                Vec4* outDir, f32* outTime, f32* outLength);
    void (*findNearestNearLength)(PathCurve* self, Vec4* pos, f32 length, VectorConstraint* anchor, Vec4* outPos,
                                  Vec4* outDir, f32* outTime, f32* outLength);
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
