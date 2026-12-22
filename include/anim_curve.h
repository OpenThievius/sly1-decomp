// SPDX-License-Identifier: CC0-1.0
// The curves of an animation (animation.h): what a track moves over time. There are four families, one for
// each kind of value (a position, a rotation, a scale, a single float), each with its factory
// (CreatePositionCurve and so on) and a method table for each kind of curve in it. The values are parts of
// an object's local pose, in its parent's frame.
//
// Curves are sampled at a time in seconds of the clip. The rates they give are multiplied by speed, the
// clip's playing speed, so that they come out per second of game time.
#ifndef ANIM_CURVE_H
#define ANIM_CURVE_H

#include "placed_object.h"
#include "pose_source.h"

struct BufferedStream;     // the level data a curve is read from
struct Animation;
struct BlendAnimation;
struct PositionCurve;
struct RotationCurve;
struct ScaleCurve;
struct ScalarCurve;

// The flags of a sample.
enum CurveSampleFlag {
    CURVE_SAMPLE_BEFORE_KEY = 0x1,      // a time exactly at a key is the end of the segment before it
};

// A key of a curve of vectors: a position, Euler angles or a scale for each axis, with the slopes into and
// out of it per second.
struct __attribute__((aligned(16))) VectorKey {
    f32 time;
    Vec4 value;
    Vec4 inTangent;
    Vec4 outTangent;
};

// ---------------------------------------------------------------------------------------------
// A blend of animations: its combined tracks have curves that mix the curves of several clips.

// The head of each item of a blend; the owners of blends put fields of their own after it.
struct BlendEntry {
    f32 weight;             // the item's share of the blend, 0 leaves it out
    Animation* clip;        // null for an empty item
};

// The stretch of a cyclic clip from one of its markers to the next, or, in a sequence, that of the blend.
struct BlendKeyRange {
    f32 start;              // seconds into the cycle
    f32 length;             // seconds; the last range runs round the cycle's end
};

// The markers a blend keeps its clips in step by (the footfalls of a walk, for one): every clip passes
// each marker as the blend does.
struct BlendSequence {
    s32 rangeOffset;        // the offset of an item's own ranges, rangeCount of them, from its BlendEntry
    s32 rangeCount;
    BlendKeyRange* ranges;  // the blend's
};

// ---------------------------------------------------------------------------------------------
// The scalar curves: a float over time. They are the axes of the other families' curves of kind AXIS, and
// a track's chain twist and morph channel weights.

enum ScalarCurveKind {
    SCALAR_CURVE_KIND_HERMITE = 0,
    SCALAR_CURVE_KIND_BEZIER = 1,
    SCALAR_CURVE_KIND_LINEAR = 2,
    SCALAR_CURVE_KIND_ANGLE_BLEND = 3,  // made by code, not read (BuildCombinedBlendAnimation)
    SCALAR_CURVE_KIND_WEIGHT_BLEND = 4, // the same
};

// The methods of a kind of scalar curve. outValue, outRate and outTimes may be null.
struct ScalarCurveMethods {
    void (*evaluate)(ScalarCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags, f32* outValue, f32* outRate);
    void (*read)(ScalarCurve* self, BufferedStream* stream);        // null for a blend
    void (*getTimes)(ScalarCurve* self, s32* outCount, f32** outTimes); // the keys' times, in back memory
    void* reserved;
};

typedef void (*ScalarCurveEvaluateFn)(ScalarCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags, f32* outValue, f32* outRate);
typedef void (*ScalarCurveReadFn)(ScalarCurve* self, BufferedStream* stream);
typedef void (*ScalarCurveGetTimesFn)(ScalarCurve* self, s32* outCount, f32** outTimes);

struct ScalarCurve {
    const ScalarCurveMethods* vt;
    s32 kind;                  // ScalarCurveKind
};

// How the tangent of a key was made in the animation tool. The curve is evaluated by the tangents
// themselves, but for a held key.
enum ScalarKeyTangentType {
    SCALAR_KEY_TANGENT_FREE = 1,        // set by hand
    SCALAR_KEY_TANGENT_LINEAR = 2,      // toward the next key
    SCALAR_KEY_TANGENT_FLAT = 3,
    SCALAR_KEY_TANGENT_SMOOTH = 4,      // the same on both sides
    SCALAR_KEY_TANGENT_HOLD = 5,        // the key's value holds until the next key
};

struct HermiteScalarKey {
    f32 time;
    f32 value;
    s32 inTangentType;      // ScalarKeyTangentType
    f32 inSlope;            // per second
    s32 outTangentType;
    f32 outSlope;
};

struct BezierScalarKey {
    f32 time;
    f32 value;
    s32 inTangentType;      // ScalarKeyTangentType
    f32 inHandleTime;
    f32 inHandleValue;
    s32 outTangentType;
    f32 outHandleTime;
    f32 outHandleValue;
};

struct LinearScalarKey {
    f32 time;
    f32 value;
};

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

// The mean of the clips' angles by weight, round the circle: a combined track's chain twist.
struct AngleBlendScalarCurve : ScalarCurve {
    BlendAnimation* blend;
    BlendSequence* sequence;  // null to keep the clips in step by their whole length
    ScalarCurve** targets;    // each item's curve; null for one whose clip does not move the object, whose
                              // rest value stands in
};

// The sum of the clips' values by weight: the weight of a combined track's morph channel.
struct WeightBlendScalarCurve : AngleBlendScalarCurve {
    s32 channel;
};

// ---------------------------------------------------------------------------------------------
// The position curves.

enum PositionCurveKind {
    POSITION_CURVE_KIND_AXIS = 0,
    POSITION_CURVE_KIND_KEYED = 1,
    POSITION_CURVE_KIND_BLEND = 2,      // made by code, not read
};

// The methods of a kind of position curve. outPosition, outVelocity and outTimes may be null; an owner is
// given the sample to adjust (its adjustAttachedPosition method).
struct PositionCurveMethods {
    void (*evaluate)(PositionCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags, Vec4* outPosition, Vec4* outVelocity);
    void (*read)(PositionCurve* self, BufferedStream* stream);
    void (*getTimes)(PositionCurve* self, s32* outCount, f32** outTimes);
    void* reserved;
};

typedef void (*PositionCurveEvaluateFn)(PositionCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags, Vec4* outPosition, Vec4* outVelocity);
typedef void (*PositionCurveReadFn)(PositionCurve* self, BufferedStream* stream);
typedef void (*PositionCurveGetTimesFn)(PositionCurve* self, s32* outCount, f32** outTimes);

struct PositionCurve {
    const PositionCurveMethods* vt;
    s32 kind;                       // PositionCurveKind
    s32 closed;                     // whether it ends where it began; a blend does if all its clips' do
};

// A scalar curve for each axis that moves, and the value of the others.
struct AxisPositionCurve : PositionCurve {
    Vec4 base;
    ScalarCurve* axis[3];
};

struct KeyedPositionCurve : PositionCurve {
    s32 count;
    VectorKey* keys;
};

struct BlendedPositionCurve : PositionCurve {
    BlendAnimation* blend;
    BlendSequence* sequence;
    PositionCurve** targets;        // as AngleBlendScalarCurve::targets
};

// ---------------------------------------------------------------------------------------------
// The rotation curves. Their keys are Euler angles, in radians.

enum RotationCurveKind {
    ROTATION_CURVE_KIND_AXIS = 0,
    ROTATION_CURVE_KIND_KEYED = 1,
    ROTATION_CURVE_KIND_BLEND = 2,      // made by code, not read
};

// The methods of a kind of rotation curve. The outputs may be null; an owner is given the rotation to
// offset (its applyFrameOffsetToPose method).
struct RotationCurveMethods {
    void (*evaluate)(RotationCurve* self, PlacedObject* owner, s32 flags, Mat3* outRotation, Vec4* outSpin, f32 time, f32 speed);
    void (*getAngles)(RotationCurve* self, PlacedObject* owner, s32 flags, Vec4* outAngles, Vec4* outRates, f32 time, f32 speed);
    void (*read)(RotationCurve* self, BufferedStream* stream);
    void (*getTimes)(RotationCurve* self, s32* outCount, f32** outTimes);
};

typedef void (*RotationCurveEvaluateFn)(RotationCurve* self, PlacedObject* owner, s32 flags, Mat3* outRotation, Vec4* outSpin, f32 time, f32 speed);
typedef void (*RotationCurveGetAnglesFn)(RotationCurve* self, PlacedObject* owner, s32 flags, Vec4* outAngles, Vec4* outRates, f32 time, f32 speed);
typedef void (*RotationCurveReadFn)(RotationCurve* self, BufferedStream* stream);
typedef void (*RotationCurveGetTimesFn)(RotationCurve* self, s32* outCount, f32** outTimes);

struct RotationCurve {
    const RotationCurveMethods* vt;
    s32 kind;                       // RotationCurveKind
    s32 closed;                     // as PositionCurve::closed
};

struct AxisRotationCurve : RotationCurve {
    Vec4 base;
    ScalarCurve* axis[3];
};

struct KeyedRotationCurve : RotationCurve {
    s32 count;
    VectorKey* keys;
};

struct BlendedRotationCurve : RotationCurve {
    BlendAnimation* blend;
    BlendSequence* sequence;
    RotationCurve** targets;        // as AngleBlendScalarCurve::targets
    s32 composeRotations;           // mix the clips' rotations, not their angles, which only suits small
                                    // differences (SetBlendRotationsComposed)
};

// ---------------------------------------------------------------------------------------------
// The scale curves.

enum ScaleCurveKind {
    SCALE_CURVE_KIND_AXIS = 0,
    SCALE_CURVE_KIND_KEYED = 1,
};

struct ScaleCurveMethods {
    void (*evaluate)(ScaleCurve* self, PlacedObject* owner, s32 flags, Mat3* outScale, f32 time);
    void (*read)(ScaleCurve* self, BufferedStream* stream);
    void (*getTimes)(ScaleCurve* self, s32* outCount, f32** outTimes);
    void* reserved;
};

typedef void (*ScaleCurveEvaluateFn)(ScaleCurve* self, PlacedObject* owner, s32 flags, Mat3* outScale, f32 time);
typedef void (*ScaleCurveReadFn)(ScaleCurve* self, BufferedStream* stream);
typedef void (*ScaleCurveGetTimesFn)(ScaleCurve* self, s32* outCount, f32** outTimes);

struct ScaleCurve {
    const ScaleCurveMethods* vt;
    s32 kind;                  // ScaleCurveKind
};

struct AxisScaleCurve : ScaleCurve {
    Vec4 base;
    ScalarCurve* axis[3];
};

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
typedef char check_WeightBlendScalarCurve[sizeof(WeightBlendScalarCurve) == 0x18 ? 1 : -1];
typedef char check_AxisPositionCurve[sizeof(AxisPositionCurve) == 0x30 ? 1 : -1];
typedef char check_KeyedPositionCurve[sizeof(KeyedPositionCurve) == 0x14 ? 1 : -1];
typedef char check_BlendedPositionCurve[sizeof(BlendedPositionCurve) == 0x18 ? 1 : -1];
typedef char check_AxisRotationCurve[sizeof(AxisRotationCurve) == 0x30 ? 1 : -1];
typedef char check_KeyedRotationCurve[sizeof(KeyedRotationCurve) == 0x14 ? 1 : -1];
typedef char check_BlendedRotationCurve[sizeof(BlendedRotationCurve) == 0x1C ? 1 : -1];
typedef char check_AxisScaleCurve[sizeof(AxisScaleCurve) == 0x30 ? 1 : -1];
typedef char check_KeyedScaleCurve[sizeof(KeyedScaleCurve) == 0x10 ? 1 : -1];

#endif
