// SPDX-License-Identifier: CC0-1.0
// Animation curves: the curves of a class 0x83 (animation.h), four families of objects with a
// table of functions each. Written for this project from what the game's code does
// (docs/DISC.md "Animations").
//
// Four factories make them, each by the curve's kind (stored at +4): CreatePositionCurve the
// position curves (tables g_axisPositionCurveMethods, g_vectorKeyPositionCurveMethods,
// g_blendedPositionCurveMethods), CreateRotationCurve the rotation curves
// (g_axisRotationCurveMethods, g_keyedRotationCurveMethods, g_blendedRotationCurveMethods),
// CreateScaleCurve the scale curves (g_axisScaleCurveMethods, g_keyedScaleCurveMethods) and
// CreateScalarCurve the scalar curves (g_hermiteScalarCurveMethods ...
// g_valueBlendScalarCurveMethods). AnimationTrack holds them (LoadAnimation). Each family has its
// own base table (g_aimPoseSourceBases's words 10..25: four tables of four slots nothing refers
// to), so the families are four classes of their own, with no common type: each family's code
// reads a curve through its own type ({table, kind}).
//
// Every field line ends with its offset; the sizes are the factories' allocations.
#ifndef ANIM_CURVE_H
#define ANIM_CURVE_H

#include "placed_object.h"
#include "attachment.h"

struct BufferedStream;     // the level stream a curve is read from (ReadBufferedS16 and friends)
struct Animation;
struct BlendAnimation;
struct PositionCurve;
struct RotationCurve;
struct ScaleCurve;
struct ScalarCurve;

// ---------------------------------------------------------------------------------------------
// The scalar curves: one float over time. CreateScalarCurve makes them, by kind 0..4: Hermite keys,
// Bezier keys, linear keys, and the two blends. They are a track's chain twist and morph weights,
// and each axis of the axis kinds of the position, rotation and scale curves.

// The eval method evaluates at `key`, a time in seconds of the clip (the value and its slope,
// either may be 0; `scale` multiplies the slope, the player's speed, so it comes out per second of
// game time), the read method reads the curve from the stream (0 for the blends), the times method
// gives the key times (a count and a new array, which may be 0). The floats come right after the
// owner.
typedef void (*ScalarCurveEval)(ScalarCurve* self, PlacedObject* owner, f32 key, f32 scale, s32 flags, f32* outValue, f32* outSlope);
typedef void (*ScalarCurveRead)(ScalarCurve* self, BufferedStream* stream);
typedef void (*ScalarCurveTimes)(ScalarCurve* self, s32* outCount, f32** outTimes);
struct ScalarCurveVt {
    ScalarCurveEval eval;
    ScalarCurveRead read;
    ScalarCurveTimes times;
    void* reserved;            // 0 in all five tables and in the family's base table (g_aimPoseSourceBases.scalar); no code calls it
};

// ScalarCurve::kind: the curve's type, as the stream and BuildCombinedBlendAnimation give it to
// CreateScalarCurve.
enum ScalarCurveKind {
    SCALAR_CURVE_KIND_HERMITE = 0,      // HermiteScalarCurve: keys with slopes
    SCALAR_CURVE_KIND_BEZIER = 1,       // BezierScalarCurve: keys with handles
    SCALAR_CURVE_KIND_LINEAR = 2,       // LinearScalarCurve: straight between the keys
    SCALAR_CURVE_KIND_ANGLE_BLEND = 3,  // AngleBlendScalarCurve: the blend's items mixed as angles
    SCALAR_CURVE_KIND_VALUE_BLEND = 4,  // ValueBlendScalarCurve: the blend's items' values summed
};

struct ScalarCurve {
    const ScalarCurveVt* vt;
    s32 kind;                  // ScalarCurveKind (CreateScalarCurve); calls go through vt; never read
};

// A key of a kind 0 curve (g_hermiteScalarCurveMethods): a Hermite key, a value with the slopes into
// and out of it, each side with a kind byte (ReadHermiteScalarCurve reads, EvaluateHermiteScalarCurve
// evaluates).
struct HermiteScalarKey {
    f32 time;               // seconds (the stream's 1/60 s count times 1/60)
    f32 value;
    s32 inKind;             // never read; the in side's kind [inference: it stands before inSlope as
                            // outKind before outSlope, and BuildPathSpeedProfile writes both the same]
    f32 inSlope;            // the slope into the key (value per second), the segment ending here
    s32 outKind;            // SCALAR_KEY_HOLD holds the value over the segment the key starts
    f32 outSlope;           // the slope out of the key, the segment starting here
};

// A key of a kind 1 curve (g_bezierScalarCurveMethods): a Bezier key, a value with a handle on each
// side, each side with a kind byte (ReadBezierScalarCurve).
struct BezierScalarKey {
    f32 time;
    f32 value;
    s32 inKind;             // a stream byte never read, as HermiteScalarKey::inKind
    f32 inHandleTime;       // the in-handle's time, read from the stream (ReadBezierScalarCurve); the segment ending at this key passes it as SolveBezierSegment's endHandleTime
    f32 inHandleValue;      // the in-handle's value: value minus the stream's offset; SolveBezierSegment's endHandleValue
    s32 outKind;            // SCALAR_KEY_HOLD holds the value over the segment it starts (EvaluateBezierScalarCurve)
    f32 outHandleTime;      // the out-handle's time; SolveBezierSegment's startHandleTime for the segment this key starts
    f32 outHandleValue;     // the out-handle's value: value plus the stream's offset; SolveBezierSegment's startHandleValue
};

// A key of a kind 2 curve (g_linearScalarCurveMethods): linear (ReadLinearScalarCurve, EvaluateLinearScalarCurve).
struct LinearScalarKey {
    f32 time;
    f32 value;
};

// Kinds 0..2: a count and the keys.
struct HermiteScalarCurve : ScalarCurve {
    s32 count;
    HermiteScalarKey* keys;
};
struct BezierScalarCurve : ScalarCurve {
    s32 count;
    BezierScalarKey* keys;
};
struct LinearScalarCurve : ScalarCurve {
    s32 count;
    LinearScalarKey* keys;
};

// The blend curves (the scalar kinds 3 and 4, and kind 2 of the position and rotation curves) see
// the blend animation they belong to (BlendAnimation, animation.h): its length, and its items, each
// a weight and a clip first (BlendEntry), itemCount of them itemStride bytes apart.
struct BlendEntry {
    f32 weight;             // the item's share of the blend, 0 skips it
    Animation* clip;        // the item's animation, whose curves the blend's slot i holds
};
// A key range of a blend: a stretch of a cycle between two markers. In an item it is the clip's own
// (FillBlendItemKeyRanges: the time of one marker and the time to the next, round the clip's end for
// the last); in a sequence it is the blend's (ComputeBlendedDuration: the items' lengths summed by
// weight, the starts chained from the blend's weighted phase).
struct BlendKeyRange {
    f32 start;              // seconds into the cycle
    f32 length;             // seconds; 0 skips the range (FindCyclicRangeIndex)
};
// A key sequence of a blend (BlendAnimation::sequences): the blend's own ranges, and where each
// item keeps its ranges for the same markers.
struct BlendSequence {
    s32 rangeOffset;        // the offset of an item's rangeCount ranges in its record
    s32 rangeCount;
    BlendKeyRange* ranges;  // the blend's ranges, rangeCount of them
};

// Kinds 3 and 4: a weighted mix of other scalar curves, one for each item of the blend
// (EvaluateAngleBlendCurve mixes angles, EvaluateValueBlendCurve sums values).
struct AngleBlendScalarCurve : ScalarCurve {
    BlendAnimation* blend;    // the blend animation whose items weight the targets
    BlendSequence* sequence; // the key sequence that maps the blend's time onto each clip's, or 0
    ScalarCurve** targets; // item i's curve, or 0 (the owner's own value stands in)
};
struct ValueBlendScalarCurve : AngleBlendScalarCurve {
    s32 index;              // the morph channel it mixes (the owner's defaultValues[index] stands in)
};

// ---------------------------------------------------------------------------------------------
// The position curves: a vector over time. CreatePositionCurve makes them, by kind 0..2.

// The eval method evaluates (owner, key, scale, mode, out value, out slope), then tells the owner (its
// adjust-attached-position method); the read method reads the curve; the times method gives the key
// times. The order is the weight curves' (ScalarCurveEval).
typedef void (*PositionCurveEval)(PositionCurve* self, PlacedObject* owner, f32 key, f32 scale, s32 mode, void* outValue, void* outSlope);
typedef void (*PositionCurveRead)(PositionCurve* self, BufferedStream* stream);
typedef void (*PositionCurveTimes)(PositionCurve* self, s32* outCount, f32** outTimes);
struct PositionCurveVt {
    PositionCurveEval eval;
    PositionCurveRead read;
    PositionCurveTimes times;
    void* reserved;                 // 0 in all three tables and in the family's base table (g_aimPoseSourceBases.position); no code calls it
};

// PositionCurve::kind (CreatePositionCurve).
enum PositionCurveKind {
    POSITION_CURVE_KIND_AXIS = 0,   // AxisPositionCurve: a scalar curve per axis
    POSITION_CURVE_KIND_KEYED = 1,  // VectorKeyPositionCurve: vector keys
    POSITION_CURVE_KIND_BLEND = 2,  // BlendedPositionCurve: a blend's items mixed
};

struct PositionCurve {
    const PositionCurveVt* vt;
    s32 kind;                       // PositionCurveKind (CreatePositionCurve); calls go through vt; never read
    s32 closed;                     // the curve ends where it began (each kind sets it as it
                                    // reads; a blend, kind 2, only when all its targets are)
};

// A key of a kind 1 curve: a time and three vectors, a Hermite key of a vector (ReadVectorKeys reads
// it, EvaluateVectorKeyCurve evaluates it from one key's value and outTangent to the next one's
// value and inTangent).
struct __attribute__((aligned(16))) VectorKey {
    f32 time;
    Vec4 value;             // a position, Euler angles (radians) or a scale per axis
    Vec4 inTangent;         // the slope into the key, per second
    Vec4 outTangent;        // the slope out of the key, per second
};

// Kind 0 (g_axisPositionCurveMethods, 0x30 bytes): a base vector and a scalar curve for each axis (ReadAxisCurves
// reads them, GatherAxisCurveTimes gathers their key times).
// closed: the first and last values are under 1.0 apart (or there are none).
struct AxisPositionCurve : PositionCurve {
    Vec4 base;
    ScalarCurve* axis[3];
    u8 reserved[4];
};

// Kind 1 (g_vectorKeyPositionCurveMethods, 0x14 bytes).
// closed: the last key is within 1.0 of the first (squared) or there is one key.
struct VectorKeyPositionCurve : PositionCurve {
    s32 count;
    VectorKey* keys;
};

// Kind 2 (g_blendedPositionCurveMethods, 0x18 bytes): a blend, never read from the stream; BuildCombinedBlendAnimation
// makes it (EvaluateBlendedPositionCurve evaluates it).
struct BlendedPositionCurve : PositionCurve {
    BlendAnimation* blend;     // the blend animation whose items weight the targets
    BlendSequence* sequence; // the key sequence that maps the blend's time onto each clip's, or 0
    PositionCurve** targets; // item i's curve, or 0 (the owner's own position stands in)
};

// ---------------------------------------------------------------------------------------------
// The rotation curves: an orientation over time. CreateRotationCurve makes them, by kind 0..2.
// The eval method evaluates the matrix (kind 0's get method gives the orientation), the times
// method gives the key times (kind 0 and 1), and the read method reads the curve from the stream.
typedef void (*RotationCurveEval)(RotationCurve* self, PlacedObject* owner, s32 mode, void* outRot, void* outVec, f32 key, f32 scale);
// The get method gives the angles (and the state vector) of the same evaluation, without the
// matrix: the kind 2 blend (EvaluateBlendedRotationCurve) mixes its targets' angles by it.
typedef void (*RotationCurveGet)(RotationCurve* self, PlacedObject* owner, s32 mode, void* outAngles, void* outVec, f32 key, f32 scale);
typedef void (*RotationCurveRead)(RotationCurve* self, BufferedStream* stream);
typedef void (*RotationCurveTimes)(RotationCurve* self, s32* outCount, f32** outTimes);
struct RotationCurveVt {
    RotationCurveEval eval;
    RotationCurveGet get;
    RotationCurveRead read;
    RotationCurveTimes times;
};

// RotationCurve::kind (CreateRotationCurve).
enum RotationCurveKind {
    ROTATION_CURVE_KIND_AXIS = 0,   // AxisRotationCurve: an angle curve per axis
    ROTATION_CURVE_KIND_KEYED = 1,  // KeyedRotationCurve: vector keys of angles
    ROTATION_CURVE_KIND_BLEND = 2,  // BlendedRotationCurve: a blend's items mixed
};

struct RotationCurve {
    const RotationCurveVt* vt;
    s32 kind;                       // RotationCurveKind (CreateRotationCurve); calls go through vt; never read
    s32 closed;                     // the curve ends where it began, as PositionCurve::closed
};

// Kind 0 (g_axisRotationCurveMethods, 0x30 bytes): as the position curves' kind 0, and a flag set when the
// curve ends where it began (ReadAxisRotationCurve).
struct AxisRotationCurve : RotationCurve {
    Vec4 base;
    ScalarCurve* axis[3];
    u8 reserved[4];
};

// Kind 1 (g_keyedRotationCurveMethods, 0x14 bytes): keys as the position curves' kind 1.
// closed: set by ReadKeyedRotationCurve as ReadAxisRotationCurve does.
struct KeyedRotationCurve : RotationCurve {
    s32 count;
    VectorKey* keys;
};

// Kind 2 (g_blendedRotationCurveMethods, 0x1C bytes): a blend, as the position curves' kind 2 (EvaluateBlendedRotationCurve).
struct BlendedRotationCurve : RotationCurve {
    BlendAnimation* blend;     // the blend animation whose items weight the targets
    BlendSequence* sequence; // as BlendedPositionCurve::sequence
    RotationCurve** targets; // item i's curve, or 0 (the owner's own angles stand in)
    s32 multiplyRotations;  // 0 averages the items' Euler angles; set (SetBlendRotationsComposed),
                            // the items' rotations are composed by weighted axis-angle turns
};

// ---------------------------------------------------------------------------------------------
// The scale curves: CreateScaleCurve makes them, by kind 0..1.
typedef void (*ScaleCurveEval)(ScaleCurve* self, PlacedObject* owner, s32 flags, void* outScale, f32 key);
typedef void (*ScaleCurveRead)(ScaleCurve* self, BufferedStream* stream);
typedef void (*ScaleCurveTimes)(ScaleCurve* self, s32* outCount, f32** outTimes);
struct ScaleCurveVt {
    ScaleCurveEval eval;
    ScaleCurveRead read;
    ScaleCurveTimes times;
    void* reserved;            // 0 in both tables and in the family's base table (g_aimPoseSourceBases.scale); no code calls it
};

// ScaleCurve::kind (CreateScaleCurve).
enum ScaleCurveKind {
    SCALE_CURVE_KIND_AXIS = 0,      // AxisScaleCurve: a scalar curve per axis
    SCALE_CURVE_KIND_KEYED = 1,     // KeyedScaleCurve: vector keys
};

struct ScaleCurve {
    const ScaleCurveVt* vt;
    s32 kind;                  // ScaleCurveKind (CreateScaleCurve); calls go through vt; never read
};

// Kind 0 (g_axisScaleCurveMethods, 0x30 bytes): as the position curves' kind 0.
struct AxisScaleCurve : ScaleCurve {
    Vec4 base;
    ScalarCurve* axis[3];
    u8 reserved[4];
};

// Kind 1 (g_keyedScaleCurveMethods, 0x10 bytes): keys as the position curves' kind 1.
struct KeyedScaleCurve : ScaleCurve {
    s32 count;
    VectorKey* keys;
};

typedef char check_HermiteScalarKey[sizeof(HermiteScalarKey) == 0x18 ? 1 : -1];
typedef char check_BezierScalarKey[sizeof(BezierScalarKey) == 0x20 ? 1 : -1];
typedef char check_LinearScalarKey[sizeof(LinearScalarKey) == 0x08 ? 1 : -1];
typedef char check_VectorKey[sizeof(VectorKey) == 0x40 ? 1 : -1];
typedef char check_HermiteScalarCurve[sizeof(HermiteScalarCurve) == 0x10 ? 1 : -1];
typedef char check_BezierScalarCurve[sizeof(BezierScalarCurve) == 0x10 ? 1 : -1];
typedef char check_LinearScalarCurve[sizeof(LinearScalarCurve) == 0x10 ? 1 : -1];
typedef char check_AngleBlendScalarCurve[sizeof(AngleBlendScalarCurve) == 0x14 ? 1 : -1];
typedef char check_ValueBlendScalarCurve[sizeof(ValueBlendScalarCurve) == 0x18 ? 1 : -1];
typedef char check_AxisPositionCurve[sizeof(AxisPositionCurve) == 0x30 ? 1 : -1];
typedef char check_VectorKeyPositionCurve[sizeof(VectorKeyPositionCurve) == 0x14 ? 1 : -1];
typedef char check_BlendedPositionCurve[sizeof(BlendedPositionCurve) == 0x18 ? 1 : -1];
typedef char check_AxisRotationCurve[sizeof(AxisRotationCurve) == 0x30 ? 1 : -1];
typedef char check_KeyedRotationCurve[sizeof(KeyedRotationCurve) == 0x14 ? 1 : -1];
typedef char check_BlendedRotationCurve[sizeof(BlendedRotationCurve) == 0x1C ? 1 : -1];
typedef char check_AxisScaleCurve[sizeof(AxisScaleCurve) == 0x30 ? 1 : -1];
typedef char check_KeyedScaleCurve[sizeof(KeyedScaleCurve) == 0x10 ? 1 : -1];

// g_aimPoseSourceBases: an attachment's table, then the base tables of the four families of animation
// curves, in the order of their factories; nothing refers to those four.
struct AttachmentAndCurveBases {
    AttachmentMethods attachment;
    PositionCurveVt position;
    RotationCurveVt rotation;
    ScaleCurveVt scale;
    ScalarCurveVt scalar;
};

#endif
