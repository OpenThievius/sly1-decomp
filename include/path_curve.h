// SPDX-License-Identifier: CC0-1.0
// Path curves (PathCurve): key-frame curves (src/game/path_curve.cpp). A curve is a heap object that
// CreatePathCurve(kind) makes (0x1C bytes for kind 0, 0x1D0 for kind 1) and stores the table at +0 and
// the kind at +4; the load methods of classes 0x50 (LoadEffectSpawner, EffectSpawnerRecord+0x20), 0x79
// (LoadRecordMember, EffectSpawnerRecord+0x20), 0x6E (LoadPathCurveObject, PathCurveObject+0x34) and 0x63
// (LoadCameraZone, CameraZone+0x2E4) keep it and read it from the level stream with its read method.
//
// Kind 0 is the base (table g_pathCurveKind0Methods, a time-sorted list of 16-byte points); kind 1
// (SplinePathCurve, table g_pathCurveKind1Methods) keeps in and out tangents as well (a Hermite spline) and a
// cache of the samples of one segment. g_colliderClass+0x130 is an unreferenced table of the abstract base
// with lengthAtTime to endLength only (GetBaseCurveLengthAtTime, GetBaseCurveTimeAtLength and the two shared
// functions). Written for this project from what the game's code does (docs/DISC.md).
#ifndef PATH_CURVE_H
#define PATH_CURVE_H

#include "common.h"

struct PathCurve;
struct Vec4;
struct BufferedStream;
struct Quad16;
struct Mat4A;
struct Rgba;
struct VectorConstraint;   // an axis and how a difference is constrained by it (collider.cpp)

// The kinds CreatePathCurve makes (the byte the level stream gives).
enum PathCurveKind {
    PATH_CURVE_KIND_POLYLINE = 0,   // PathCurve: straight segments between the keys
    PATH_CURVE_KIND_SPLINE = 1,     // SplinePathCurve: Hermite segments with in and out tangents
};

// The points SampleSplineSegment samples one spline segment at.
#define SPLINE_SEGMENT_SAMPLE_COUNT 20

// The table (14 slots, 4 bytes each), with the parameters both kinds' functions take; kind 1's
// functions take its SplinePathCurve, and in fillLengths kind 1's returns nothing. endTime and
// endLength are shared by both kinds. The searches findNearestPoint, findNearestNearTime and
// findNearestNearLength find the point of the curve nearest pos (its difference from pos
// constrained by anchor when there is one) and give that point, the curve's direction there, its
// time and its arc length, each when its pointer is not null; the last two search from the segment
// of a time or of an arc length outwards.
struct PathCurveVt {
    void (*read)(PathCurve* self, BufferedStream* stream);                       // load, then calls fillLengths (ReadPathCurve, ReadSplinePathCurve)
    void (*sampleAtTime)(PathCurve* self, f32 t, Vec4* pos, Vec4* dir);          // the point and direction at a time
    void (*sampleAtLength)(PathCurve* self, f32 length, Vec4* pos, Vec4* dir);   // the point and direction at an arc length
    void (*drawSegment)(PathCurve* self, s32 idx, Mat4A* matrix, u8* camera, const Rgba* color, s32 depthTest); // draws segment idx through matrix (kind 1 ignores depthTest)
    void (*transformPoints)(PathCurve* self, Mat4A* from, Mat4A* to);            // moves the points from one frame to another
    f32 (*lengthAtTime)(PathCurve* self, f32 t);                                 // arc length at a time
    f32 (*timeAtLength)(PathCurve* self, f32 t);                                 // the time of an arc length
    f32 (*endTime)(PathCurve* self);                                             // last time (GetPathCurveEndTime)
    f32 (*endLength)(PathCurve* self);                                           // last arc length (GetPathCurveEndLength)
    f32 (*fillLengths)(PathCurve* self);                                         // after loading: fills the arc lengths
    void (*findNearestPoint)(PathCurve* self, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength); // the nearest point
    void (*findNearestNearTime)(PathCurve* self, f32 t, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength); // the nearest point, from time t
    void (*findNearestNearLength)(PathCurve* self, f32 length, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength); // the nearest point, from an arc length
    void* m13;                                                                   // 0 in both tables; no code calls it
};

// Kind 0 (0x1C bytes). The count, times, arc lengths and points are read in this order by
// ReadPathCurve (wrap first); the arc lengths are filled by fillLengths.
struct PathCurve {
    const PathCurveVt* vt;
    s32 kind;               // 0 or 1
    s32 wrap;               // nonzero, the times repeat (WrapCurveTime)
    s32 count;              // number of keys
    f32* times;             // sorted, count entries
    f32* lengths;           // the arc length at each key, count entries
    Vec4* points;           // count points of 16 bytes
};

// Kind 1 (0x1D0 bytes, table g_pathCurveKind1Methods): a spline. SampleSplineSegment samples one segment (the
// one in sampledSegment, -1 after loading) into samples and its arc lengths into sampleLengths.
struct SplinePathCurve : PathCurve {
    Vec4* inTan;            // count tangents of 16 bytes
    Vec4* outTan;
    u8 reservedAfterTangents[12];
    f32 samples[SPLINE_SEGMENT_SAMPLE_COUNT][4];    // the samples of one segment
    f32 sampleLengths[SPLINE_SEGMENT_SAMPLE_COUNT]; // their arc lengths
    s32 sampledSegment;       // the segment sampled, or -1
    u8 reservedTail[12];
};

typedef char check_PathCurve[sizeof(PathCurve) == 0x1C ? 1 : -1];
typedef char check_SplinePathCurve[sizeof(SplinePathCurve) == 0x1D0 ? 1 : -1];

#endif
