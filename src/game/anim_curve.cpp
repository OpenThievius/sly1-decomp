// SPDX-License-Identifier: CC0-1.0
// The curves of animations (anim_curve.h): every kind of position, rotation, scale and scalar curve, how each is read
// and evaluated, and the functions that create one of a kind.
#include "common.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "buffered_stream.h"
#include "placed_object.h"
#include "animation.h"
#include "anim_curve.h"
#include "scalar_math.h"
#include "functions/blend_animation.h"
#include "functions/buffered_stream.h"
#include "functions/class_descriptors.h"
#include "functions/curve_segment.h"
#include "functions/global_tables.h"
#include "functions/heap.h"
#include "functions/math_helpers.h"
#include "functions/matrix.h"
#include "functions/memory_set.h"
#include "functions/anim_curve.h"
#include "functions/sort.h"
#include "functions/vector_math.h"

// How near its first key a curve has to end to be closed, in units and in radians.
#define CURVE_CLOSED_DISTANCE 1.0f
#define CURVE_CLOSED_ANGLE 0.01f

// Finds the segment of a curve a time is in: *outKey is the key it starts at, and the outputs that are not
// null get the time into it and its length. The keys are records of stride bytes that begin with their
// times, and there must be at least two. A time before the first key or past the last one is taken in the
// first or the last segment. With CURVE_SAMPLE_BEFORE_KEY a time at a key is in the segment that ends there,
// at the first key in the last segment (the curve taken as a cycle).
void FindCurveSegment(f32 time, s32 flags, s32 stride, s32 count, u8* keys, f32* outSegmentTime, f32* outSegmentLength,
                      u8** outKey)
{
    s32 hi = count;
    s32 lo = 1;

    // The first key after the time, but never the very first.
    while (lo != hi) {
        s32 mid = (hi + lo) / 2;
        f32 keyTime = *(f32*)(keys + stride * mid);
        if (time < keyTime) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    if (lo >= count) {
        lo = count - 1;
    }
    s32 beforeKey = flags & CURVE_SAMPLE_BEFORE_KEY;
    lo--;
    u8* segment = keys + stride * lo;

    if (beforeKey && *(f32*)segment == time) {
        segment -= stride;
        if (segment < keys) {
            segment += (count - 1) * stride;
            time = *(f32*)(segment + stride);
        }
    }

    if (outSegmentTime) {
        *outSegmentTime = time - *(f32*)segment;
    }
    if (outSegmentLength) {
        *outSegmentLength = *(f32*)(segment + stride) - *(f32*)segment;
    }
    *outKey = segment;
}

// The same over the keys of a curve.
template <class Key>
static inline void FindKeySegment(f32 time, s32 flags, s32 count, Key* keys, f32* outSegmentTime, f32* outSegmentLength,
                                  Key** outKey)
{
    FindCurveSegment(time, flags, sizeof(Key), count, (u8*)keys, outSegmentTime, outSegmentLength, (u8**)outKey);
}

// The times of a curve's keys, in back memory.
template <class Curve>
static inline void GetKeyTimes(Curve* self, s32* outCount, f32** outTimes)
{
    *outCount = self->count;
    if (outTimes) {
        *outTimes = (f32*)AllocateBackMemory(*outCount * sizeof(f32));
        for (s32 i = 0; i < *outCount; i++) {
            (*outTimes)[i] = self->keys[i].time;
        }
    }
}

// The matrix that scales by x, y and z.
static inline void BuildScaleMatrix(const Vec4& scale, Mat3* out)
{
    FillMemory(out, 0, sizeof(Mat3));
    out->r[0].x = scale.x;
    out->r[1].y = scale.y;
    out->r[2].z = scale.z;
}

// Reads the time of a key, which the level data give in ticks.
static inline f32 ReadKeyTime(BufferedStream* stream)
{
    return (f32)ReadStreamS16(stream) * ANIMATION_SECONDS_PER_TICK;
}

// Samples a scalar curve that stays at a key's value.
template <class Key>
static inline void HoldKeyValue(const Key* key, f32* outValue, f32* outRate)
{
    if (outValue) {
        *outValue = key->value;
    }
    if (outRate) {
        *outRate = 0.0f;
    }
}

// The methods of the families' base curves, which have no keys and set no value.
void EvaluateNoPositionCurve(PositionCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags, Vec4* outPosition,
                             Vec4* outVelocity)
{
}

void GetNoPositionCurveTimes(PositionCurve* self, s32* outCount, f32** outTimes)
{
    *outCount = 0;
    if (outTimes) {
        *outTimes = NULL;
    }
}

void EvaluateNoRotationCurve(RotationCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                             Mat3* outRotation, Vec4* outSpin)
{
}

void GetNoRotationCurveAngles(RotationCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                              Vec4* outAngles, Vec4* outRates)
{
}

void GetNoRotationCurveTimes(RotationCurve* self, s32* outCount, f32** outTimes)
{
    *outCount = 0;
    if (outTimes) {
        *outTimes = NULL;
    }
}

void EvaluateNoScaleCurve(ScaleCurve* self, PlacedObject* owner, f32 time, s32 flags, Mat3* outScale)
{
}

void GetNoScaleCurveTimes(ScaleCurve* self, s32* outCount, f32** outTimes)
{
    *outCount = 0;
    if (outTimes) {
        *outTimes = NULL;
    }
}

void EvaluateNoScalarCurve(ScalarCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags, f32* outValue, f32* outRate)
{
}

void GetNoScalarCurveTimes(ScalarCurve* self, s32* outCount, f32** outTimes)
{
    *outCount = 0;
    if (outTimes) {
        *outTimes = NULL;
    }
}

void ReadHermiteScalarCurve(HermiteScalarCurve* self, BufferedStream* stream)
{
    self->count = ReadStreamU16(stream);
    self->keys = (HermiteScalarKey*)AllocateFrontMemory(sizeof(HermiteScalarKey) * self->count);
    for (s32 i = 0; i < self->count; i++) {
        HermiteScalarKey* key = &self->keys[i];
        key->time = ReadKeyTime(stream);
        key->value = ReadStreamFloat(stream);
        key->inTangentType = ReadStreamS8(stream);
        key->outTangentType = ReadStreamS8(stream);
        key->inSlope = ReadStreamFloat(stream);
        key->outSlope = ReadStreamFloat(stream);
    }
}

void EvaluateHermiteScalarCurve(HermiteScalarCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                                f32* outValue, f32* outRate)
{
    f32 segmentTime;
    f32 segmentLength;
    HermiteScalarKey* start;
    FindKeySegment(time, flags, self->count, self->keys, &segmentTime, &segmentLength, &start);
    if (start->outTangentType == SCALAR_KEY_TANGENT_HOLD) {
        HoldKeyValue(start, outValue, outRate);
        return;
    }
    EvaluateHermiteSegment(segmentLength, segmentTime, speed, start->value, start->outSlope, start[1].value,
                           start[1].inSlope, outValue, outRate, NULL);
}

void GetHermiteScalarCurveTimes(HermiteScalarCurve* self, s32* outCount, f32** outTimes)
{
    GetKeyTimes(self, outCount, outTimes);
}

void ReadBezierScalarCurve(BezierScalarCurve* self, BufferedStream* stream)
{
    self->count = ReadStreamU16(stream);
    self->keys = (BezierScalarKey*)AllocateFrontMemory(sizeof(BezierScalarKey) * self->count);
    for (s32 i = 0; i < self->count; i++) {
        BezierScalarKey* key = &self->keys[i];
        key->time = ReadKeyTime(stream);
        key->value = ReadStreamFloat(stream);
        key->inTangentType = ReadStreamS8(stream);
        key->outTangentType = ReadStreamS8(stream);
        // The handles' values are stored as offsets, the in-handle's as how far below the key it is.
        key->inHandleTime = ReadStreamFloat(stream);
        f32 inOffset = ReadStreamFloat(stream);
        key->inHandleValue = key->value - inOffset;
        key->outHandleTime = ReadStreamFloat(stream);
        f32 outOffset = ReadStreamFloat(stream);
        key->outHandleValue = key->value + outOffset;
    }
}

void EvaluateBezierScalarCurve(BezierScalarCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags, f32* outValue,
                               f32* outRate)
{
    f32 segmentTime;
    f32 segmentLength;
    BezierScalarKey* start;
    FindKeySegment(time, flags, self->count, self->keys, &segmentTime, &segmentLength, &start);
    if (start->outTangentType == SCALAR_KEY_TANGENT_HOLD) {
        HoldKeyValue(start, outValue, outRate);
        return;
    }
    EvaluateBezierSegment(segmentLength, segmentTime, speed, start->value, start->outHandleTime, start->outHandleValue,
                       start[1].value, start[1].inHandleTime, start[1].inHandleValue, outValue, outRate, NULL);
}

void GetBezierScalarCurveTimes(BezierScalarCurve* self, s32* outCount, f32** outTimes)
{
    GetKeyTimes(self, outCount, outTimes);
}

void EvaluateLinearScalarCurve(LinearScalarCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags, f32* outValue,
                               f32* outRate)
{
    f32 segmentTime;
    f32 segmentLength;
    LinearScalarKey* start;
    FindKeySegment(time, flags, self->count, self->keys, &segmentTime, &segmentLength, &start);
    if (segmentLength < 0.0001f) {
        HoldKeyValue(start, outValue, outRate);
        return;
    }
    if (outValue) {
        f32 fraction = segmentTime / segmentLength;
        *outValue = Lerp(fraction, start->value, start[1].value);
    }
    if (outRate) {
        *outRate = speed * (start[1].value - start->value) / segmentLength;
    }
}

void ReadLinearScalarCurve(LinearScalarCurve* self, BufferedStream* stream)
{
    self->count = ReadStreamU16(stream);
    self->keys = (LinearScalarKey*)AllocateFrontMemory(self->count * sizeof(LinearScalarKey));
    for (s32 i = 0; i < self->count; i++) {
        LinearScalarKey* key = &self->keys[i];
        key->time = ReadKeyTime(stream);
        key->value = ReadStreamFloat(stream);
    }
}

void GetLinearScalarCurveTimes(LinearScalarCurve* self, s32* outCount, f32** outTimes)
{
    GetKeyTimes(self, outCount, outTimes);
}

// Samples the curves of kind AXIS of the vector families: each axis that has a scalar curve is sampled from
// it, and the others keep base's value. The outputs may be null.
void EvaluateAxisCurves(ScalarCurve** curves, PlacedObject* owner, f32 time, f32 speed, s32 flags, Vec4* base,
                        Vec4* outValue, Vec4* outRate)
{
    if (outValue) {
        *outValue = *base;
    }
    if (outRate) {
        Vu0::Q(*outRate) = Vu0::Zero();
    }
    for (s32 i = 0; i < 3; i++) {
        ScalarCurve* curve = curves[i];
        if (curve) {
            curve->vt->evaluate(curve, owner, time, speed, flags, outValue ? &outValue->x + i : NULL,
                                outRate ? &outRate->x + i : NULL);
        }
    }
}

// Reads the data of a curve of kind AXIS: a bit for each axis that has a curve, the base value, and the
// curves, each its kind and its keys.
void ReadAxisCurves(ScalarCurve** curves, Vec4* base, BufferedStream* stream)
{
    s32 axisMask = ReadStreamU8(stream);
    ReadStreamVector3(stream, base);
    for (s32 axis = 0; axis < 3; axis++) {
        s32 present = axisMask & 1;
        axisMask >>= 1;
        if (present) {
            ScalarCurve* curve = CreateScalarCurve(ReadStreamU8(stream));
            if (curve->vt->read) {
                curve->vt->read(curve, stream);
            }
            curves[axis] = curve;
        }
    }
}

// Collects the times of all the keys of a curve of kind AXIS, sorted and each once, in back memory.
void GatherAxisCurveTimes(ScalarCurve** curves, s32* outCount, f32** outTimes)
{
    s32 counts[3];
    f32* times[3];
    s32 i;
    for (i = 0; i < 3; i++) {
        if (curves[i]) {
            curves[i]->vt->getTimes(curves[i], &counts[i], &times[i]);
        } else {
            counts[i] = 0;
            times[i] = NULL;
        }
    }
    s32 total = counts[0] + counts[1] + counts[2];
    if (total == 0) {
        *outCount = 0;
        if (outTimes) {
            *outTimes = NULL;
        }
        return;
    }
    f32* merged = (f32*)AllocateBackMemory(total * sizeof(f32));
    f32* write = merged;
    for (i = 0; i < 3; i++) {
        CopyMemory(write, times[i], counts[i] * sizeof(f32));
        write += counts[i];
    }
    SortElements(merged, total, sizeof(f32), (ElementCompareFn)CompareFloats);
    // The first time stays; keep each of the others that differs from the one before it.
    write = merged + 1;
    f32* read = write;
    total--;
    while (--total >= 0) {
        if (*read != write[-1]) {
            *write++ = *read;
        }
        read++;
    }
    *outCount = write - merged;
    if (outTimes) {
        *outTimes = merged;
    }
}

// Samples the curves of kind KEYED of the vector families. The outputs may be null.
void EvaluateVectorKeyCurve(s32 count, VectorKey* keys, f32 time, f32 speed, s32 flags, Vec4* outValue, Vec4* outRate)
{
    f32 segmentTime;
    f32 segmentLength;
    VectorKey* start;
    FindKeySegment(time, flags, count, keys, &segmentTime, &segmentLength, &start);
    EvaluateHermiteVectorSegment(segmentLength, segmentTime, speed, &start[0].value, &start[0].outTangent, &start[1].value,
                                 &start[1].inTangent, outValue, outRate, NULL);
}

void ReadVectorKeys(s32* outCount, VectorKey** outKeys, BufferedStream* stream)
{
    s32 count = ReadStreamU16(stream);
    VectorKey* keys = (VectorKey*)AllocateFrontMemory(count * sizeof(VectorKey));
    for (s32 i = 0; i < count; i++) {
        VectorKey* key = &keys[i];
        key->time = ReadKeyTime(stream);
        ReadStreamVector3(stream, &key->value);
        ReadStreamVector3(stream, &key->inTangent);
        ReadStreamVector3(stream, &key->outTangent);
    }
    *outCount = count;
    *outKeys = keys;
}

void GetVectorKeyTimes(s32 count, VectorKey* keys, s32* outCount, f32** outTimes)
{
    *outCount = count;
    if (outTimes) {
        *outTimes = (f32*)AllocateBackMemory(count * sizeof(f32));
        for (s32 i = 0; i < *outCount; i++) {
            (*outTimes)[i] = keys[i].time;
        }
    }
}

void EvaluateAxisPositionCurve(AxisPositionCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                               Vec4* outPosition, Vec4* outVelocity)
{
    EvaluateAxisCurves(self->axis, owner, time, speed, flags, &self->base, outPosition, outVelocity);
    if (owner && owner->descriptor()->adjustPosePosition) {
        owner->descriptor()->adjustPosePosition(owner, outPosition, outVelocity);
    }
}

void ReadAxisPositionCurve(AxisPositionCurve* self, BufferedStream* stream)
{
    Vec4 firstPosition;
    Vec4 lastPosition;
    s32 count;
    f32* times;

    ReadAxisCurves(self->axis, &self->base, stream);
    PushBackMemoryMark();
    self->vt->getTimes(self, &count, &times);
    if (count != 0) {
        self->vt->evaluate(self, NULL, times[0], 1.0f, 0, &firstPosition, NULL);
        self->vt->evaluate(self, NULL, times[count - 1], 1.0f, 0, &lastPosition, NULL);
        self->closed = Vu0::Distance(firstPosition, lastPosition) < CURVE_CLOSED_DISTANCE;
    } else {
        self->closed = 1;
    }
    PopBackMemoryMark();
}

void GetAxisPositionCurveTimes(AxisPositionCurve* self, s32* outCount, f32** outTimes)
{
    GatherAxisCurveTimes(self->axis, outCount, outTimes);
}

void EvaluateKeyedPositionCurve(KeyedPositionCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                                Vec4* outPosition, Vec4* outVelocity)
{
    EvaluateVectorKeyCurve(self->count, self->keys, time, speed, flags, outPosition, outVelocity);
    if (owner && owner->descriptor()->adjustPosePosition) {
        owner->descriptor()->adjustPosePosition(owner, outPosition, outVelocity);
    }
}

void ReadKeyedPositionCurve(KeyedPositionCurve* self, BufferedStream* stream)
{
    ReadVectorKeys(&self->count, &self->keys, stream);
    if (self->count < 2) {
        self->closed = 1;
    } else {
        u128 gap = Vu0::Sub(Vu0::Q(self->keys[0].value), Vu0::Q(self->keys[self->count - 1].value));
        self->closed = Vu0::ToFloat(Vu0::Dot(gap, gap)) < CURVE_CLOSED_DISTANCE * CURVE_CLOSED_DISTANCE;
    }
}

void GetKeyedPositionCurveTimes(KeyedPositionCurve* self, s32* outCount, f32** outTimes)
{
    GetVectorKeyTimes(self->count, self->keys, outCount, outTimes);
}

void EvaluateAxisRotationCurve(AxisRotationCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                               Mat3* outRotation, Vec4* outSpin)
{
    Vec4 angles;
    Vec4 rates;
    EvaluateAxisCurves(self->axis, owner, time, speed, flags, &self->base, outRotation ? &angles : NULL, outSpin ? &rates : NULL);
    if (outRotation) {
        BuildEulerRotationMatrix(&angles, outRotation);
    }
    if (outSpin) {
        ConvertEulerRatesToSpin(&angles, &rates, outSpin);
    }
    if (owner) {
        owner->descriptor()->applyFrameOffsetToPose(owner, outRotation, outSpin);
    }
}

void GetAxisRotationCurveAngles(AxisRotationCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                                Vec4* outAngles, Vec4* outRates)
{
    EvaluateAxisCurves(self->axis, owner, time, speed, flags, &self->base, outAngles, outRates);
}

void ReadAxisRotationCurve(AxisRotationCurve* self, BufferedStream* stream)
{
    Mat3 firstRotation;
    Mat3 lastRotation;
    Mat3 turn;
    Vec4 axis;
    s32 count;
    f32* times;
    f32 angle;

    ReadAxisCurves(self->axis, &self->base, stream);
    PushBackMemoryMark();
    self->vt->getTimes(self, &count, &times);
    if (count > 0) {
        self->vt->evaluate(self, NULL, times[0], 1.0f, 0, &firstRotation, NULL);
        self->vt->evaluate(self, NULL, times[count - 1], 1.0f, 0, &lastRotation, NULL);
        ComputeTurnBetweenRotations(&firstRotation, &lastRotation, &turn);
        ConvertMatrixToAxisAngle(&turn, &angle, &axis);
        self->closed = angle < CURVE_CLOSED_ANGLE;
    } else {
        self->closed = 1;
    }
    PopBackMemoryMark();
}

void GetAxisRotationCurveTimes(AxisRotationCurve* self, s32* outCount, f32** outTimes)
{
    GatherAxisCurveTimes(self->axis, outCount, outTimes);
}

void EvaluateKeyedRotationCurve(KeyedRotationCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                                Mat3* outRotation, Vec4* outSpin)
{
    Vec4 angles;
    Vec4 rates;
    EvaluateVectorKeyCurve(self->count, self->keys, time, speed, flags, outRotation ? &angles : NULL, outSpin ? &rates : NULL);
    if (outRotation) {
        BuildEulerRotationMatrix(&angles, outRotation);
    }
    if (outSpin) {
        ConvertEulerRatesToSpin(&angles, &rates, outSpin);
    }
    if (owner) {
        owner->descriptor()->applyFrameOffsetToPose(owner, outRotation, outSpin);
    }
}

void GetKeyedRotationCurveAngles(KeyedRotationCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                                 Vec4* outAngles, Vec4* outRates)
{
    EvaluateVectorKeyCurve(self->count, self->keys, time, speed, flags, outAngles, outRates);
}

void ReadKeyedRotationCurve(KeyedRotationCurve* self, BufferedStream* stream)
{
    Mat3 firstRotation;
    Mat3 lastRotation;
    Mat3 turn;
    Vec4 axis;
    f32 angle;

    ReadVectorKeys(&self->count, &self->keys, stream);
    if (self->count < 2) {
        self->closed = 1;
    } else {
        BuildEulerRotationMatrix(&self->keys[0].value, &firstRotation);
        BuildEulerRotationMatrix(&self->keys[self->count - 1].value, &lastRotation);
        ComputeTurnBetweenRotations(&firstRotation, &lastRotation, &turn);
        ConvertMatrixToAxisAngle(&turn, &angle, &axis);
        self->closed = angle < CURVE_CLOSED_ANGLE;
    }
}

void GetKeyedRotationCurveTimes(KeyedRotationCurve* self, s32* outCount, f32** outTimes)
{
    GetVectorKeyTimes(self->count, self->keys, outCount, outTimes);
}

void EvaluateAxisScaleCurve(AxisScaleCurve* self, PlacedObject* owner, f32 time, s32 flags, Mat3* outScale)
{
    Vec4 scale;
    EvaluateAxisCurves(self->axis, owner, time, 1.0f, flags, &self->base, outScale ? &scale : NULL, NULL);
    if (outScale) {
        BuildScaleMatrix(scale, outScale);
    }
}

void ReadAxisScaleCurve(AxisScaleCurve* self, BufferedStream* stream)
{
    ReadAxisCurves(self->axis, &self->base, stream);
}

void GetAxisScaleCurveTimes(AxisScaleCurve* self, s32* outCount, f32** outTimes)
{
    GatherAxisCurveTimes(self->axis, outCount, outTimes);
}

void EvaluateKeyedScaleCurve(KeyedScaleCurve* self, PlacedObject* owner, f32 time, s32 flags, Mat3* outScale)
{
    Vec4 scale;
    EvaluateVectorKeyCurve(self->count, self->keys, time, 1.0f, flags, outScale ? &scale : NULL, NULL);
    if (outScale) {
        BuildScaleMatrix(scale, outScale);
    }
}

void ReadKeyedScaleCurve(KeyedScaleCurve* self, BufferedStream* stream)
{
    ReadVectorKeys(&self->count, &self->keys, stream);
}

void GetKeyedScaleCurveTimes(KeyedScaleCurve* self, s32* outCount, f32** outTimes)
{
    GetVectorKeyTimes(self->count, self->keys, outCount, outTimes);
}

// How far through a blend a time is, as a fraction: of the blend's length, or, with a sequence, of the range the
// time is in, whose index goes to *rangeIndex. Every clip is played at the same phase.
static inline f32 GetBlendPhase(BlendSequence* sequence, BlendAnimation* blend, f32 time, s32* rangeIndex)
{
    if (!sequence) {
        return time / blend->length;
    }
    f32 rangeTime;
    *rangeIndex = FindCyclicRangeIndex(time, blend->length, sequence->rangeCount, sequence->ranges, &rangeTime);
    return rangeTime / sequence->ranges[*rangeIndex].length;
}

// The time an item's clip is at when the blend is at a phase, and how fast it plays against the blend.
static inline f32 GetBlendItemTime(BlendAnimation* blend, BlendSequence* sequence, BlendEntry* entry, f32 phase,
                                   s32 rangeIndex, f32* outClipRate)
{
    f32 clipTime;
    if (!sequence) {
        f32 length = entry->clip->length;
        *outClipRate = length / blend->length;
        clipTime = phase * length;
    } else {
        BlendKeyRange* range = &GetEntryRanges(entry, sequence->rangeOffset)[rangeIndex];
        clipTime = range->start + phase * range->length;
        if (entry->clip->length < clipTime) {
            clipTime -= entry->clip->length;
        }
        *outClipRate = range->length / sequence->ranges[rangeIndex].length;
    }
    return clipTime;
}

// Computes the sum of the clips' positions and of their velocities by weight. The weights are used as they
// are: the owner of the blend keeps their sum 1.
void EvaluateBlendedPositionCurve(BlendedPositionCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                                  Vec4* outPosition, Vec4* outVelocity)
{
    Vec4 position;
    Vec4 velocity;
    if (outPosition) {
        Vu0::Q(*outPosition) = Vu0::Zero();
    }
    if (outVelocity) {
        Vu0::Q(*outVelocity) = Vu0::Zero();
    }
    BlendSequence* sequence = self->sequence;
    BlendAnimation* blend = self->blend;
    s32 rangeIndex;
    f32 phase = GetBlendPhase(sequence, blend, time, &rangeIndex);
    for (s32 i = 0; i < blend->itemCount; i++) {
        BlendEntry* entry = GetBlendEntry(blend->items, blend->itemStride, i);
        if (entry->weight == 0.0f) {
            continue;
        }
        PositionCurve* target = self->targets[i];
        if (!target) {
            if (outPosition) {
                u128 sum = Vu0::Q(*outPosition);
                u128 weight = Vu0::Scalar(entry->weight);
                Vu0::Q(*outPosition) = Vu0::MulAddX(sum, Vu0::Q(owner ? owner->initialPos : g_zeroVector), weight);
            }
        } else {
            f32 clipRate;
            f32 clipTime = GetBlendItemTime(blend, sequence, entry, phase, rangeIndex, &clipRate);
            target->vt->evaluate(target, owner, clipTime, clipRate * speed, flags, outPosition ? &position : NULL,
                                 outVelocity ? &velocity : NULL);
            if (outPosition) {
                Vu0::Q(*outPosition) = Vu0::MulAddX(Vu0::Q(*outPosition), Vu0::Q(position), Vu0::LoadScalar(entry->weight));
            }
            if (outVelocity) {
                Vu0::Q(*outVelocity) = Vu0::MulAddX(Vu0::Q(*outVelocity), Vu0::Q(velocity), Vu0::LoadScalar(entry->weight));
            }
        }
    }
    if (owner && owner->descriptor()->adjustPosePosition) {
        owner->descriptor()->adjustPosePosition(owner, outPosition, outVelocity);
    }
}

// Mixes the clips' rotations by weight. By default their Euler angles are summed, which is right only while
// they are close together; with composeRotations each clip's rotation in turn is turned toward the mix of
// those before it, by their share of the weight so far. The spin comes from the sum of the angles' rates, at
// the summed angles.
// Bug: with composeRotations the angles are not summed, so the spin is taken as if they were all 0.
void EvaluateBlendedRotationCurve(BlendedRotationCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                                  Mat3* outRotation, Vec4* outSpin)
{
    Vec4 angles;
    Vec4 angleSum;
    Vec4 rates;
    Vec4 rateSum;
    if (outRotation) {
        Vu0::Q(angleSum) = Vu0::Zero();
    }
    if (outSpin) {
        Vu0::Q(rateSum) = Vu0::Zero();
    }
    BlendSequence* sequence = self->sequence;
    BlendAnimation* blend = self->blend;
    s32 rangeIndex;
    f32 phase = GetBlendPhase(sequence, blend, time, &rangeIndex);
    f32 totalWeight = 0.0f;
    for (s32 i = 0; i < blend->itemCount; i++) {
        BlendEntry* entry = GetBlendEntry(blend->items, blend->itemStride, i);
        if (entry->weight == 0.0f) {
            continue;
        }
        RotationCurve* target = self->targets[i];
        if (!target) {
            if (outRotation) {
                angles = owner ? owner->initialAngles : g_zeroVector;
            }
        } else {
            f32 clipRate;
            f32 clipTime = GetBlendItemTime(blend, sequence, entry, phase, rangeIndex, &clipRate);
            target->vt->getAngles(target, owner, clipTime, clipRate * speed, flags, outRotation ? &angles : NULL,
                                  outSpin ? &rates : NULL);
            if (outSpin) {
                Vu0::Q(rateSum) = Vu0::MulAddX(Vu0::Q(rateSum), Vu0::Q(rates), Vu0::LoadScalar(entry->weight));
            }
        }
        if (!outRotation) {
            continue;
        }
        if (self->composeRotations) {
            if (totalWeight == 0.0f) {
                BuildEulerRotationMatrix(&angles, outRotation);
            } else {
                Vec4 axis;
                Mat3 entryRotation;
                Mat3 turn;
                f32 angle;
                BuildEulerRotationMatrix(&angles, &entryRotation);
                ComputeTurnBetweenRotations(&entryRotation, outRotation, &turn);
                ConvertMatrixToAxisAngle(&turn, &angle, &axis);
                BuildAxisAngleMatrix(&axis, angle * totalWeight / (totalWeight + entry->weight), &turn);
                *outRotation = MulRotation(turn, entryRotation);
            }
            totalWeight += entry->weight;
        } else {
            Vu0::Q(angleSum) = Vu0::MulAddX(Vu0::Q(angleSum), Vu0::Q(angles), Vu0::LoadScalar(entry->weight));
        }
    }
    if (outRotation && !self->composeRotations) {
        BuildEulerRotationMatrix(&angleSum, outRotation);
    }
    if (outSpin) {
        ConvertEulerRatesToSpin(&angleSum, &rateSum, outSpin);
    }
    if (owner) {
        owner->descriptor()->applyFrameOffsetToPose(owner, outRotation, outSpin);
    }
}

// Mixes the clips' chain twists by weight. The mean is kept round the circle: each clip in turn moves it the
// short way toward its own angle, by its share of the weight so far. A clip that does not move the owner
// counts with the twist the owner has now.
void EvaluateAngleBlendCurve(AngleBlendScalarCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                             f32* outAngle, f32* outRate)
{
    f32 rateSum = 0.0f;
    f32 angle = 0.0f;
    f32 clipAngle;
    f32* clipAngleOut;
    if (outAngle) {
        clipAngleOut = &clipAngle;
    } else {
        clipAngle = 0.0f;
        clipAngleOut = NULL;
    }
    f32 rate;
    f32* rateOut;
    if (outRate) {
        rateOut = &rate;
    } else {
        rate = 0.0f;
        rateOut = NULL;
    }
    BlendSequence* sequence = self->sequence;
    BlendAnimation* blend = self->blend;
    f32 totalWeight = 0.0f;
    s32 rangeIndex;
    f32 phase = GetBlendPhase(sequence, blend, time, &rangeIndex);
    for (s32 i = 0; i < blend->itemCount; i++) {
        BlendEntry* entry = GetBlendEntry(blend->items, blend->itemStride, i);
        if (entry->weight == 0.0f) {
            continue;
        }
        ScalarCurve* target = self->targets[i];
        if (!target) {
            if (owner) {
                f32 turn = WrapAngle(owner->linkRecord->chainTwist - angle);
                angle += turn * entry->weight / (totalWeight + entry->weight);
            }
        } else {
            f32 clipRate;
            f32 clipTime = GetBlendItemTime(blend, sequence, entry, phase, rangeIndex, &clipRate);
            target->vt->evaluate(target, owner, clipTime, clipRate * speed, flags, clipAngleOut, rateOut);
            if (totalWeight == 0.0f) {
                angle = clipAngle;
            } else {
                f32 turn = WrapAngle(WrapAngle(clipAngle) - angle);
                angle += turn * entry->weight / (totalWeight + entry->weight);
            }
            rateSum += entry->weight * rate;
        }
        totalWeight += entry->weight;
        angle = WrapAngle(angle);
    }
    if (outAngle) {
        *outAngle = angle;
    }
    if (outRate) {
        *outRate = rateSum;
    }
}

// Computes the sum by weight of the clips' weights for a morph channel.
void EvaluateWeightBlendCurve(WeightBlendScalarCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                              f32* outValue, f32* outRate)
{
    f32 rateSum = 0.0f;
    f32 valueSum = 0.0f;
    f32 value;
    f32* valueOut;
    if (outValue) {
        valueOut = &value;
    } else {
        value = 0.0f;
        valueOut = NULL;
    }
    f32 rate;
    f32* rateOut;
    if (outRate) {
        rateOut = &rate;
    } else {
        rate = 0.0f;
        rateOut = NULL;
    }
    BlendSequence* sequence = self->sequence;
    BlendAnimation* blend = self->blend;
    s32 rangeIndex;
    f32 phase = GetBlendPhase(sequence, blend, time, &rangeIndex);
    for (s32 i = 0; i < blend->itemCount; i++) {
        BlendEntry* entry = GetBlendEntry(blend->items, blend->itemStride, i);
        if (entry->weight == 0.0f) {
            continue;
        }
        ScalarCurve* target = self->targets[i];
        if (!target) {
            if (owner) {
                valueSum += entry->weight * owner->model.defaultMorphWeights[self->channel];
            }
        } else {
            f32 clipRate;
            f32 clipTime = GetBlendItemTime(blend, sequence, entry, phase, rangeIndex, &clipRate);
            target->vt->evaluate(target, owner, clipTime, clipRate * speed, flags, valueOut, rateOut);
            valueSum += entry->weight * value;
            rateSum += entry->weight * rate;
        }
    }
    if (outValue) {
        *outValue = valueSum;
    }
    if (outRate) {
        *outRate = rateSum;
    }
}

// Creates a zeroed curve of a kind (PositionCurveKind), null for an unknown one.
PositionCurve* CreatePositionCurve(s32 kind)
{
    PositionCurve* curve;
    switch (kind) {
    case POSITION_CURVE_KIND_AXIS:
        curve = (PositionCurve*)AllocateZeroedFrontMemory(sizeof(AxisPositionCurve));
        curve->vt = &g_axisPositionCurveMethods;
        break;
    case POSITION_CURVE_KIND_KEYED:
        curve = (PositionCurve*)AllocateZeroedFrontMemory(sizeof(KeyedPositionCurve));
        curve->vt = &g_keyedPositionCurveMethods;
        break;
    case POSITION_CURVE_KIND_BLEND:
        curve = (PositionCurve*)AllocateZeroedFrontMemory(sizeof(BlendedPositionCurve));
        curve->vt = &g_blendedPositionCurveMethods;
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

// The same for a RotationCurveKind.
RotationCurve* CreateRotationCurve(s32 kind)
{
    RotationCurve* curve;
    switch (kind) {
    case ROTATION_CURVE_KIND_AXIS:
        curve = (RotationCurve*)AllocateZeroedFrontMemory(sizeof(AxisRotationCurve));
        curve->vt = &g_axisRotationCurveMethods;
        break;
    case ROTATION_CURVE_KIND_KEYED:
        curve = (RotationCurve*)AllocateZeroedFrontMemory(sizeof(KeyedRotationCurve));
        curve->vt = &g_keyedRotationCurveMethods;
        break;
    case ROTATION_CURVE_KIND_BLEND:
        curve = (RotationCurve*)AllocateZeroedFrontMemory(sizeof(BlendedRotationCurve));
        curve->vt = &g_blendedRotationCurveMethods;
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

// The same for a ScaleCurveKind.
ScaleCurve* CreateScaleCurve(s32 kind)
{
    ScaleCurve* curve;
    switch (kind) {
    case SCALE_CURVE_KIND_AXIS:
        curve = (ScaleCurve*)AllocateZeroedFrontMemory(sizeof(AxisScaleCurve));
        curve->vt = &g_axisScaleCurveMethods;
        break;
    case SCALE_CURVE_KIND_KEYED:
        curve = (ScaleCurve*)AllocateZeroedFrontMemory(sizeof(KeyedScaleCurve));
        curve->vt = &g_keyedScaleCurveMethods;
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

// The same for a ScalarCurveKind.
ScalarCurve* CreateScalarCurve(u32 kind)
{
    ScalarCurve* curve;
    switch (kind) {
    case SCALAR_CURVE_KIND_HERMITE:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(HermiteScalarCurve));
        curve->vt = &g_hermiteScalarCurveMethods;
        break;
    case SCALAR_CURVE_KIND_BEZIER:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(BezierScalarCurve));
        curve->vt = &g_bezierScalarCurveMethods;
        break;
    case SCALAR_CURVE_KIND_ANGLE_BLEND:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(AngleBlendScalarCurve));
        curve->vt = &g_angleBlendScalarCurveMethods;
        break;
    case SCALAR_CURVE_KIND_WEIGHT_BLEND:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(WeightBlendScalarCurve));
        curve->vt = &g_weightBlendScalarCurveMethods;
        break;
    case SCALAR_CURVE_KIND_LINEAR:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(LinearScalarCurve));
        curve->vt = &g_linearScalarCurveMethods;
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
