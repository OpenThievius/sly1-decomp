// SPDX-License-Identifier: CC0-1.0
// Animation curves (AnimCurve): the curves of a class 0x83 (animation.h), four families of objects with a
// table of functions each. Written for this project from what retail's code does
// (matching/config/us/tables.tsv, docs/DISC.md "Animations").
//
// Four factories make them, each by the curve's kind (stored at +4): CreatePositionCurve the
// position curves (tables g_positionCurveKind0Methods, g_positionCurveKind1Methods, g_positionCurveKind2Methods), CreateRotationCurve the rotation
// curves (g_rotationCurveKind0Methods, g_rotationCurveKind1Methods, g_rotationCurveKind2Methods), CreateScaleCurve the scale curves (g_scaleCurveKind0Methods,
// g_scaleCurveKind1Methods) and CreateWeightCurve the weight curves (g_weightCurveKind0Methods ... g_weightCurveKind4Methods). AnimationTrack holds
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
struct WeightCurve;

// The prefix of every curve.
struct AnimCurve {
    const void* vt;         // 0x00: the family's table
    s32 kind;               // 0x04: the kind the factory was asked for
};

// ---------------------------------------------------------------------------------------------
// The weight curves: one float over time. CreateWeightCurve makes them, by kind 0..4.

// Slot 0 evaluates at `key` (the value and its slope, either may be 0), slot 1 reads the
// curve from the stream (0 for the blends), slot 2 gives the key times (a count and a new
// array, which may be 0). The floats come right after the owner: retail's callers set $f12
// and $f13 before $a2 (EvaluateAxisCurves).
typedef void (*WeightCurveEval)(WeightCurve* self, PlacedObject* owner, f32 key, f32 scale, s32 flags, f32* outValue, f32* outSlope);
typedef void (*WeightCurveRead)(WeightCurve* self, BufferedStream* stream);
typedef void (*WeightCurveTimes)(WeightCurve* self, s32* outCount, f32** outTimes);
struct WeightCurveVt {
    WeightCurveEval eval;      // 0x00
    WeightCurveRead read;      // 0x04
    WeightCurveTimes times;    // 0x08
    void* m3;                  // 0x0C: 0
};

struct WeightCurve {
    const WeightCurveVt* vt;   // 0x00
    s32 kind;                  // 0x04: 0..4
};

// A key of a kind 0 curve (g_weightCurveKind0Methods): a value with a kind (5: a constant to the next key)
// and its tangents (ReadTangentWeightCurve reads, EvaluateTangentWeightCurve evaluates).
struct TangentWeightKey {
    f32 time;               // 0x00: seconds (the stream's 1/60 s count times 1/60)
    f32 value;              // 0x04
    s32 c;                  // 0x08
    f32 d;                  // 0x0C
    s32 kind;               // 0x10
    f32 f;                  // 0x14
};

// A key of a kind 1 curve (g_weightCurveKind1Methods), with the tangents on both sides (ReadControlPointWeightCurve).
struct ControlPointWeightKey {
    f32 time;               // 0x00
    f32 value;              // 0x04
    s32 c;                  // 0x08
    f32 inHandleTime;       // 0x0C: the in-handle's time, read from the stream (ReadControlPointWeightCurve); the segment ending at this key passes it as SolveBezierSegment's endHandleTime
    f32 inHandleValue;      // 0x10: the in-handle's value: value minus the stream's offset; SolveBezierSegment's endHandleValue
    s32 kind;               // 0x14: 5 holds the value over the segment it starts (EvaluateControlPointWeightCurve)
    f32 outHandleTime;      // 0x18: the out-handle's time; SolveBezierSegment's startHandleTime for the segment this key starts
    f32 outHandleValue;     // 0x1C: the out-handle's value: value plus the stream's offset; SolveBezierSegment's startHandleValue
};

// A key of a kind 2 curve (g_weightCurveKind2Methods): linear (ReadLinearWeightCurve, EvaluateLinearWeightCurve).
struct LinearWeightKey {
    f32 time;               // 0x00
    f32 value;              // 0x04
};

// Kinds 0..2: a count and the keys.
struct TangentWeightCurve : WeightCurve {
    s32 count;              // 0x08
    TangentWeightKey* keys; // 0x0C
};
struct ControlPointWeightCurve : WeightCurve {
    s32 count;              // 0x08
    ControlPointWeightKey* keys; // 0x0C
};
struct LinearWeightCurve : WeightCurve {
    s32 count;              // 0x08
    LinearWeightKey* keys;  // 0x0C
};

// What a blend (kinds 3 and 4) is made of: an animation-like record with a length at +0x34
// and a table of (weight, record) pairs at +0xB8 (stride +0xB0, count +0xB4).
struct BlendSource {
    u8 pad00[0x34];         // 0x00
    f32 length;             // 0x34
};
struct BlendEntry {
    f32 weight;             // 0x00
    BlendSource* sub;       // 0x04
};
struct BlendConfig {
    u8 pad00[0x34];         // 0x00
    f32 length;             // 0x34
    u8 pad38[0xB0 - 0x38];  // 0x38
    s32 stride;             // 0xB0
    s32 count;              // 0xB4
    u8* base;               // 0xB8: count records of `stride` bytes (BlendEntry first)
};
struct BlendTimeScale {
    f32 a;                  // 0x00
    f32 b;                  // 0x04
};
struct BlendSequence {
    s32 stride;             // 0x00: the offset of a record's (start, scale) pairs
    s32 count;              // 0x04
    BlendTimeScale* pairs;  // 0x08
};

// Kinds 3 and 4: a weighted mix of other weight curves, one for each record of the config
// (EvaluateAngleBlendCurve mixes angles, EvaluateValueBlendCurve sums values).
struct AngleBlendWeightCurve : WeightCurve {
    BlendConfig* cfg;      // 0x08
    BlendSequence* seq;    // 0x0C
    WeightCurve** targets; // 0x10: one for each record of cfg
};
struct ValueBlendWeightCurve : AngleBlendWeightCurve {
    s32 index;              // 0x14
};

// ---------------------------------------------------------------------------------------------
// The position curves: a vector over time. CreatePositionCurve makes them, by kind 0..2.

// Slot 0 evaluates (owner, key, scale, mode, out value, out slope), then tells the owner
// (its slot 44); slot 1 reads the curve; slot 2 gives the key times. The order is the weight
// curves' (WeightCurveEval): retail's callers set $f12 and $f13 before $a3 (ReadAxisPositionCurve),
// and $f12 or $f13 before the mode's $a2 where nothing else orders them (RefineNearestAnimationPathTime,
// HandleAgentNotification; matching/docs/toolchain/alias-classes.md, "A prototype's parameter order").
typedef void (*PositionCurveEval)(PositionCurve* self, PlacedObject* owner, f32 key, f32 scale, s32 mode, void* outValue, void* outSlope);
typedef void (*PositionCurveRead)(PositionCurve* self, BufferedStream* stream);
typedef void (*PositionCurveTimes)(PositionCurve* self, s32* outCount, f32** outTimes);
struct PositionCurveVt {
    PositionCurveEval eval;         // 0x00
    PositionCurveRead read;         // 0x04
    PositionCurveTimes times;       // 0x08
    void* m3;                       // 0x0C: 0
};

struct PositionCurve {
    const PositionCurveVt* vt;      // 0x00
    s32 kind;                       // 0x04: 0..2
    s32 closed;                     // 0x08: the curve ends where it began (each kind sets it as it
                                    // reads; a blend, kind 2, only when all its targets are)
};

// A key of a kind 1 curve: a time and three vectors (ReadVectorKeys reads it, EvaluateVectorKeyCurve
// evaluates it).
struct __attribute__((aligned(16))) VectorKey {
    f32 time;               // 0x00
    u8 pad04[0x10 - 0x04];  // 0x04
    Vec4 v0;                // 0x10
    Vec4 v1;                // 0x20
    Vec4 v2;                // 0x30
};

// Kind 0 (g_positionCurveKind0Methods, 0x30 bytes): a base vector and a weight curve for each axis (ReadAxisCurves
// reads them, GatherAxisCurveTimes gathers their key times).
// closed: the first and last values are under 1.0 apart (or there are none).
struct AxisPositionCurve : PositionCurve {
    u8 pad0C[0x10 - 0x0C];     // 0x0C
    Vec4 base;                 // 0x10
    WeightCurve* axis[3];      // 0x20
    u8 pad2C[0x30 - 0x2C];     // 0x2C
};

// Kind 1 (g_positionCurveKind1Methods, 0x14 bytes).
// closed: the last key is within 1.0 of the first (squared) or there is one key.
struct VectorKeyPositionCurve : PositionCurve {
    s32 count;                  // 0x0C
    VectorKey* keys;            // 0x10
};

// Kind 2 (g_positionCurveKind2Methods, 0x18 bytes): nothing read yet.
struct PositionCurveKind2 : PositionCurve {
    BlendConfig* cfg;       // 0xC: the records it mixes (EvaluateBlendedPositionCurve)
    BlendSequence* seq;     // 0x10: the time map, or 0
    PositionCurve** targets; // 0x14: one for each record of cfg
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
    WeightCurve* axis[3];      // 0x20
    u8 pad2C[0x30 - 0x2C];     // 0x2C
};

// Kind 1 (g_rotationCurveKind1Methods, 0x14 bytes): keys as the position curves' kind 1.
// closed: set by ReadKeyedRotationCurve as ReadAxisRotationCurve does.
struct KeyedRotationCurve : RotationCurve {
    s32 count;                  // 0x0C
    VectorKey* keys;            // 0x10
};

// Kind 2 (g_rotationCurveKind2Methods, 0x1C bytes): a blend, as the position curves' kind 2 (EvaluateBlendedRotationCurve).
struct RotationCurveKind2 : RotationCurve {
    BlendConfig* cfg;       // 0x0C: the records it mixes
    BlendSequence* seq;     // 0x10: the time map, or 0
    RotationCurve** targets; // 0x14: one for each record of cfg
    s32 multiplyRotations;  // 0x18: 0 mixes the angles, otherwise the rotations are multiplied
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
    void* m3;                  // 0x0C: 0
};

struct ScaleCurve {
    const ScaleCurveVt* vt;    // 0x00
    s32 kind;                  // 0x04: 0..1
};

// Kind 0 (g_scaleCurveKind0Methods, 0x30 bytes): as the position curves' kind 0.
struct AxisScaleCurve : ScaleCurve {
    u8 pad08[0x10 - 0x08];     // 0x08
    Vec4 base;                 // 0x10
    WeightCurve* axis[3];      // 0x20
    u8 pad2C[0x30 - 0x2C];     // 0x2C
};

// Kind 1 (g_scaleCurveKind1Methods, 0x10 bytes): keys as the position curves' kind 1.
struct KeyedScaleCurve : ScaleCurve {
    s32 count;                  // 0x08
    VectorKey* keys;            // 0x0C
};

typedef char check_AnimCurve[sizeof(AnimCurve) == 0x08 ? 1 : -1];
typedef char check_TangentWeightKey[sizeof(TangentWeightKey) == 0x18 ? 1 : -1];
typedef char check_ControlPointWeightKey[sizeof(ControlPointWeightKey) == 0x20 ? 1 : -1];
typedef char check_LinearWeightKey[sizeof(LinearWeightKey) == 0x08 ? 1 : -1];
typedef char check_VectorKey[sizeof(VectorKey) == 0x40 ? 1 : -1];
typedef char check_TangentWeightCurve[sizeof(TangentWeightCurve) == 0x10 ? 1 : -1];
typedef char check_ControlPointWeightCurve[sizeof(ControlPointWeightCurve) == 0x10 ? 1 : -1];
typedef char check_LinearWeightCurve[sizeof(LinearWeightCurve) == 0x10 ? 1 : -1];
typedef char check_AngleBlendWeightCurve[sizeof(AngleBlendWeightCurve) == 0x14 ? 1 : -1];
typedef char check_ValueBlendWeightCurve[sizeof(ValueBlendWeightCurve) == 0x18 ? 1 : -1];
typedef char check_AxisPositionCurve[sizeof(AxisPositionCurve) == 0x30 ? 1 : -1];
typedef char check_VectorKeyPositionCurve[sizeof(VectorKeyPositionCurve) == 0x14 ? 1 : -1];
typedef char check_PositionCurveKind2[sizeof(PositionCurveKind2) == 0x18 ? 1 : -1];
typedef char check_AxisRotationCurve[sizeof(AxisRotationCurve) == 0x30 ? 1 : -1];
typedef char check_KeyedRotationCurve[sizeof(KeyedRotationCurve) == 0x14 ? 1 : -1];
typedef char check_RotationCurveKind2[sizeof(RotationCurveKind2) == 0x1C ? 1 : -1];
typedef char check_AxisScaleCurve[sizeof(AxisScaleCurve) == 0x30 ? 1 : -1];
typedef char check_KeyedScaleCurve[sizeof(KeyedScaleCurve) == 0x10 ? 1 : -1];

#endif
