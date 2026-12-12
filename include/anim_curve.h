// SPDX-License-Identifier: CC0-1.0
// Animation curves (AnimCurve): the curves of a class 0x83 (animation.h), four families of objects with a
// table of functions each. Written for this project from what retail's code does
// (matching/config/us/tables.tsv, docs/DISC.md "Animations").
//
// Four factories make them, each by the curve's kind (stored at +4): CreatePositionCurve the
// position curves (tables g_positionCurveKind0Methods, g_positionCurveKind1Methods, g_positionCurveKind2Methods), CreateRotationCurve the rotation
// curves (g_rotationCurveKind0Methods, g_rotationCurveKind1Methods, g_rotationCurveKind2Methods), CreateScaleCurve the scale curves (g_scaleCurveKind0Methods,
// g_scaleCurveKind1Methods) and CreateScalarCurve the scalar curves (g_scalarCurveKind0Methods ... g_scalarCurveKind4Methods). AnimationTrack holds
// them (LoadAnimation). Each family has its own base table (g_aimPoseSourceBases's words 10..25: four
// tables of four slots nothing refers to), so the families are four classes of their own, with
// no common type but the prefix every curve begins with, {table, kind}: AnimCurve.
//
// Every field line ends with its offset; the sizes are the factories' allocations.
#ifndef ANIM_CURVE_H
#define ANIM_CURVE_H

#include "placed_object.h"

struct BufferedStream;     // the level stream a curve is read from (ReadBufferedS16 and friends)
struct Animation;
struct PositionCurve;
struct RotationCurve;
struct ScaleCurve;
struct ScalarCurve;

// The prefix of every curve.
struct AnimCurve {
    const void* vt;         // 0x00: the family's table (ScalarCurveVt, PositionCurveVt, RotationCurveVt or
                            // ScaleCurveVt); no code reads a curve through this prefix, each family's own type does
    s32 kind;               // 0x04: the kind the factory was asked for
};

// ---------------------------------------------------------------------------------------------
// The scalar curves: one float over time. CreateScalarCurve makes them, by kind 0..4: Hermite keys,
// Bezier keys, linear keys, and the two blends. They are a track's chain twist and morph weights,
// and each axis of the axis kinds of the position, rotation and scale curves.

// Slot 0 evaluates at `key`, a time in seconds of the clip (the value and its slope, either may be
// 0; `scale` multiplies the slope, the player's speed, so it comes out per second of game time),
// slot 1 reads the curve from the stream (0 for the blends), slot 2 gives the key times (a count
// and a new array, which may be 0). The floats come right after the owner: retail's callers set
// $f12 and $f13 before $a2 (EvaluateAxisCurves).
typedef void (*ScalarCurveEval)(ScalarCurve* self, PlacedObject* owner, f32 key, f32 scale, s32 flags, f32* outValue, f32* outSlope);
typedef void (*ScalarCurveRead)(ScalarCurve* self, BufferedStream* stream);
typedef void (*ScalarCurveTimes)(ScalarCurve* self, s32* outCount, f32** outTimes);
struct ScalarCurveVt {
    ScalarCurveEval eval;      // 0x00
    ScalarCurveRead read;      // 0x04
    ScalarCurveTimes times;    // 0x08
    void* m3;                  // 0x0C: 0 in all five tables; no code calls it
};

struct ScalarCurve {
    const ScalarCurveVt* vt;   // 0x00
    s32 kind;                  // 0x04: 0..4
};

// A key of a kind 0 curve (g_scalarCurveKind0Methods): a Hermite key, a value with the slopes into
// and out of it, each side with a kind byte (ReadHermiteScalarCurve reads, EvaluateHermiteScalarCurve
// evaluates).
struct HermiteScalarKey {
    f32 time;               // 0x00: seconds (the stream's 1/60 s count times 1/60)
    f32 value;              // 0x04
    s32 inKind;             // 0x08: never read; the in side's kind [inference: it stands before inSlope as
                            // outKind before outSlope, and BuildPathSpeedProfile writes both the same]
    f32 inSlope;            // 0x0C: the slope into the key (value per second), the segment ending here
    s32 outKind;            // 0x10: SCALAR_KEY_HOLD holds the value over the segment the key starts
    f32 outSlope;           // 0x14: the slope out of the key, the segment starting here
};

// A key of a kind 1 curve (g_scalarCurveKind1Methods): a Bezier key, a value with a handle on each
// side, each side with a kind byte (ReadBezierScalarCurve).
struct BezierScalarKey {
    f32 time;               // 0x00
    f32 value;              // 0x04
    s32 inKind;             // 0x08: a stream byte never read, as HermiteScalarKey::inKind
    f32 inHandleTime;       // 0x0C: the in-handle's time, read from the stream (ReadBezierScalarCurve); the segment ending at this key passes it as SolveBezierSegment's endHandleTime
    f32 inHandleValue;      // 0x10: the in-handle's value: value minus the stream's offset; SolveBezierSegment's endHandleValue
    s32 outKind;            // 0x14: SCALAR_KEY_HOLD holds the value over the segment it starts (EvaluateBezierScalarCurve)
    f32 outHandleTime;      // 0x18: the out-handle's time; SolveBezierSegment's startHandleTime for the segment this key starts
    f32 outHandleValue;     // 0x1C: the out-handle's value: value plus the stream's offset; SolveBezierSegment's startHandleValue
};

// A key of a kind 2 curve (g_scalarCurveKind2Methods): linear (ReadLinearScalarCurve, EvaluateLinearScalarCurve).
struct LinearScalarKey {
    f32 time;               // 0x00
    f32 value;              // 0x04
};

// Kinds 0..2: a count and the keys.
struct HermiteScalarCurve : ScalarCurve {
    s32 count;              // 0x08
    HermiteScalarKey* keys; // 0x0C
};
struct BezierScalarCurve : ScalarCurve {
    s32 count;              // 0x08
    BezierScalarKey* keys;  // 0x0C
};
struct LinearScalarCurve : ScalarCurve {
    s32 count;              // 0x08
    LinearScalarKey* keys;  // 0x0C
};

// The blend curves (the scalar kinds 3 and 4, and kind 2 of the position and rotation curves) see
// the blend animation they belong to (BlendAnimation, animation.h) through these views, which
// this header can name before animation.h: its length, and its items, each a weight and a clip
// first (BlendEntry), itemCount of them itemStride bytes apart.
struct BlendSource {
    u8 pad00[0x34];         // 0x00
    f32 length;             // 0x34: Animation::length, seconds
};
struct BlendEntry {
    f32 weight;             // 0x00: the item's share of the blend, 0 skips it
    union {
        BlendSource* clip;  // 0x04: the item's animation, whose curves the blend's slot i holds
        Animation* animation; // 0x04: the same, as its Animation (BuildCombinedBlendAnimation)
    };
};
struct BlendConfig {
    u8 pad00[0x34];         // 0x00
    f32 length;             // 0x34: the blend's length, the weighted sum of its clips' (ComputeBlendedDuration)
    u8 pad38[0xB0 - 0x38];  // 0x38
    s32 itemStride;         // 0xB0: BlendAnimation::itemStride
    s32 itemCount;          // 0xB4: BlendAnimation::itemCount
    u8* items;              // 0xB8: BlendAnimation::itemWeights, a BlendEntry first in each
};
// A key range of a blend: a stretch of a cycle between two markers. In an item it is the clip's own
// (FillBlendItemKeyRanges: the time of one marker and the time to the next, round the clip's end for
// the last); in a sequence it is the blend's (ComputeBlendedDuration: the items' lengths summed by
// weight, the starts chained from the blend's weighted phase).
struct BlendKeyRange {
    f32 start;              // 0x00: seconds into the cycle
    f32 length;             // 0x04: seconds; 0 skips the range (FindCyclicRangeIndex)
};
// A key sequence of a blend (BlendAnimation::sequences): the blend's own ranges, and where each
// item keeps its ranges for the same markers.
struct BlendSequence {
    s32 rangeOffset;        // 0x00: the offset of an item's rangeCount ranges in its record
    s32 rangeCount;         // 0x04
    BlendKeyRange* ranges;  // 0x08: the blend's ranges, rangeCount of them
};

// Kinds 3 and 4: a weighted mix of other scalar curves, one for each item of the blend
// (EvaluateAngleBlendCurve mixes angles, EvaluateValueBlendCurve sums values).
struct AngleBlendScalarCurve : ScalarCurve {
    BlendConfig* blend;    // 0x08: the blend animation whose items weight the targets
    BlendSequence* sequence; // 0x0C: the key sequence that maps the blend's time onto each clip's, or 0
    ScalarCurve** targets; // 0x10: item i's curve, or 0 (the owner's own value stands in)
};
struct ValueBlendScalarCurve : AngleBlendScalarCurve {
    s32 index;              // 0x14: the morph channel it mixes (the owner's defaultValues[index] stands in)
};

// ---------------------------------------------------------------------------------------------
// The position curves: a vector over time. CreatePositionCurve makes them, by kind 0..2.

// Slot 0 evaluates (owner, key, scale, mode, out value, out slope), then tells the owner
// (its slot 40, adjustAttachedPosition); slot 1 reads the curve; slot 2 gives the key times. The order is the weight
// curves' (ScalarCurveEval): retail's callers set $f12 and $f13 before $a3 (ReadAxisPositionCurve),
// and $f12 or $f13 before the mode's $a2 where nothing else orders them (RefineNearestAnimationPathTime,
// HandleAgentNotification; matching/docs/toolchain/alias-classes.md, "A prototype's parameter order").
typedef void (*PositionCurveEval)(PositionCurve* self, PlacedObject* owner, f32 key, f32 scale, s32 mode, void* outValue, void* outSlope);
typedef void (*PositionCurveRead)(PositionCurve* self, BufferedStream* stream);
typedef void (*PositionCurveTimes)(PositionCurve* self, s32* outCount, f32** outTimes);
struct PositionCurveVt {
    PositionCurveEval eval;         // 0x00
    PositionCurveRead read;         // 0x04
    PositionCurveTimes times;       // 0x08
    void* m3;                       // 0x0C: 0 in all three tables; no code calls it
};

struct PositionCurve {
    const PositionCurveVt* vt;      // 0x00
    s32 kind;                       // 0x04: 0..2
    s32 closed;                     // 0x08: the curve ends where it began (each kind sets it as it
                                    // reads; a blend, kind 2, only when all its targets are)
};

// A key of a kind 1 curve: a time and three vectors, a Hermite key of a vector (ReadVectorKeys reads
// it, EvaluateVectorKeyCurve evaluates it from one key's value and outTangent to the next one's
// value and inTangent).
struct __attribute__((aligned(16))) VectorKey {
    f32 time;               // 0x00
    u8 pad04[0x10 - 0x04];  // 0x04
    Vec4 value;             // 0x10: a position, Euler angles (radians) or a scale per axis
    Vec4 inTangent;         // 0x20: the slope into the key, per second
    Vec4 outTangent;        // 0x30: the slope out of the key, per second
};

// Kind 0 (g_positionCurveKind0Methods, 0x30 bytes): a base vector and a scalar curve for each axis (ReadAxisCurves
// reads them, GatherAxisCurveTimes gathers their key times).
// closed: the first and last values are under 1.0 apart (or there are none).
struct AxisPositionCurve : PositionCurve {
    u8 pad0C[0x10 - 0x0C];     // 0x0C
    Vec4 base;                 // 0x10
    ScalarCurve* axis[3];      // 0x20
    u8 pad2C[0x30 - 0x2C];     // 0x2C
};

// Kind 1 (g_positionCurveKind1Methods, 0x14 bytes).
// closed: the last key is within 1.0 of the first (squared) or there is one key.
struct VectorKeyPositionCurve : PositionCurve {
    s32 count;                  // 0x0C
    VectorKey* keys;            // 0x10
};

// Kind 2 (g_positionCurveKind2Methods, 0x18 bytes): a blend, never read from the stream; BuildCombinedBlendAnimation
// makes it (EvaluateBlendedPositionCurve evaluates it).
struct BlendedPositionCurve : PositionCurve {
    BlendConfig* blend;     // 0xC: the blend animation whose items weight the targets
    BlendSequence* sequence; // 0x10: the key sequence that maps the blend's time onto each clip's, or 0
    PositionCurve** targets; // 0x14: item i's curve, or 0 (the owner's own position stands in)
};

// ---------------------------------------------------------------------------------------------
// The rotation curves: an orientation over time. CreateRotationCurve makes them, by kind 0..2.
// Slot 0 evaluates the matrix (slot 1 of kind 0 gives the orientation), slot 3 gives the key
// times (kind 0 and 1), and slot 2 reads the curve from the stream.
typedef void (*RotationCurveEval)(RotationCurve* self, PlacedObject* owner, s32 mode, void* outRot, void* outVec, f32 key, f32 scale);
// Slot 1 gives the angles (and the state vector) of the same evaluation, without the matrix:
// the kind 2 blend (EvaluateBlendedRotationCurve) mixes its targets' angles by it.
typedef void (*RotationCurveGet)(RotationCurve* self, PlacedObject* owner, s32 mode, void* outAngles, void* outVec, f32 key, f32 scale);
typedef void (*RotationCurveRead)(RotationCurve* self, BufferedStream* stream);
typedef void (*RotationCurveTimes)(RotationCurve* self, s32* outCount, f32** outTimes);
struct RotationCurveVt {
    RotationCurveEval eval;         // 0x00
    RotationCurveGet get;           // 0x04
    RotationCurveRead read;         // 0x08
    RotationCurveTimes times;       // 0x0C
};

struct RotationCurve {
    const RotationCurveVt* vt;      // 0x00
    s32 kind;                       // 0x04: 0..2
    s32 closed;                     // 0x08: the curve ends where it began, as PositionCurve::closed
};

// Kind 0 (g_rotationCurveKind0Methods, 0x30 bytes): as the position curves' kind 0, and a flag set when the
// curve ends where it began (ReadAxisRotationCurve).
struct AxisRotationCurve : RotationCurve {
    u8 pad0C[0x10 - 0x0C];     // 0x0C
    Vec4 base;                 // 0x10
    ScalarCurve* axis[3];      // 0x20
    u8 pad2C[0x30 - 0x2C];     // 0x2C
};

// Kind 1 (g_rotationCurveKind1Methods, 0x14 bytes): keys as the position curves' kind 1.
// closed: set by ReadKeyedRotationCurve as ReadAxisRotationCurve does.
struct KeyedRotationCurve : RotationCurve {
    s32 count;                  // 0x0C
    VectorKey* keys;            // 0x10
};

// Kind 2 (g_rotationCurveKind2Methods, 0x1C bytes): a blend, as the position curves' kind 2 (EvaluateBlendedRotationCurve).
struct BlendedRotationCurve : RotationCurve {
    BlendConfig* blend;     // 0x0C: the blend animation whose items weight the targets
    BlendSequence* sequence; // 0x10: as BlendedPositionCurve::sequence
    RotationCurve** targets; // 0x14: item i's curve, or 0 (the owner's own angles stand in)
    s32 multiplyRotations;  // 0x18: 0 averages the items' Euler angles; set (SetBlendRotationsComposed),
                            // the items' rotations are composed by weighted axis-angle turns
};

// ---------------------------------------------------------------------------------------------
// The scale curves: CreateScaleCurve makes them, by kind 0..1.
typedef void (*ScaleCurveEval)(ScaleCurve* self, PlacedObject* owner, void* mode, void* out, f32 factor);
typedef void (*ScaleCurveRead)(ScaleCurve* self, BufferedStream* stream);
typedef void (*ScaleCurveTimes)(ScaleCurve* self, s32* outCount, f32** outTimes);
struct ScaleCurveVt {
    ScaleCurveEval eval;       // 0x00
    ScaleCurveRead read;       // 0x04
    ScaleCurveTimes times;     // 0x08
    void* m3;                  // 0x0C: 0 in both tables; no code calls it
};

struct ScaleCurve {
    const ScaleCurveVt* vt;    // 0x00
    s32 kind;                  // 0x04: 0..1
};

// Kind 0 (g_scaleCurveKind0Methods, 0x30 bytes): as the position curves' kind 0.
struct AxisScaleCurve : ScaleCurve {
    u8 pad08[0x10 - 0x08];     // 0x08
    Vec4 base;                 // 0x10
    ScalarCurve* axis[3];      // 0x20
    u8 pad2C[0x30 - 0x2C];     // 0x2C
};

// Kind 1 (g_scaleCurveKind1Methods, 0x10 bytes): keys as the position curves' kind 1.
struct KeyedScaleCurve : ScaleCurve {
    s32 count;                  // 0x08
    VectorKey* keys;            // 0x0C
};

typedef char check_AnimCurve[sizeof(AnimCurve) == 0x08 ? 1 : -1];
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

#endif
