// SPDX-License-Identifier: CC0-1.0
// Curve segments: Bezier segments of a value, Hermite segments of values, vectors and rotations, the
// points and length of a Hermite segment, and the shortest duration that keeps one within an acceleration.
#include "common.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "functions/matrix.h"
#include "functions/path_curve.h"
#include "functions/math_helpers.h"
#include "functions/global_tables.h"
#include "math_constants.h"
#include "varargs.h"

// The points MeasureHermiteSegmentLength samples along a segment.
#define CURVE_LENGTH_SAMPLES 20

// The cubic c[0] u^3 + c[1] u^2 + c[2] u + c[3].
static inline f32 EvaluateCubic(const f32* c, f32 u)
{
    return u * (u * (u * c[0] + c[1]) + c[2]) + c[3];
}

// The quadratic c[0] u^2 + c[1] u + c[2].
static inline f32 EvaluateParabola(const f32* c, f32 u)
{
    return u * (u * c[0] + c[1]) + c[2];
}

// Evaluates a cubic Bezier segment of a value curve, time into a segment of the given duration. The start
// handle's time is an offset from the segment's start, the end handle's an offset back from its end.
// Writes the value and the slope (scaled by rateScale), each when given; no acceleration is worked out.
void EvaluateBezierSegment(f32 duration, f32 time, f32 rateScale, f32 startValue, f32 startHandleTime, f32 startHandleValue,
                           f32 endValue, f32 endHandleTime, f32 endHandleValue, f32* outValue, f32* outSlope, f32* outAccel)
{
    f32 coeff[4];
    f32 param;
    // The curve parameter at the time: the ends are known, between them the time cubic is bisected.
    if (time < 0.0001f) {
        param = 0.0f;
    } else if (duration - time < 0.0001f) {
        param = 1.0f;
    } else {
        f32 endTimeTangent = (duration - endHandleTime) * 3.0f;
        f32 startTimeTangent = startHandleTime * 3.0f;
        f32 lo = 0.0f;
        f32 hi = 1.0f;
        coeff[0] = startTimeTangent - endTimeTangent + duration;
        coeff[1] = endTimeTangent - startTimeTangent - startTimeTangent;
        coeff[2] = startTimeTangent;
        coeff[3] = -time;
        for (s32 step = 0; step < 16; step++) {
            f32 mid = lo + 1.0f / (1 << (step + 1));
            f32 residual = EvaluateCubic(coeff, mid);
            if (residual < 0.0f) {
                lo = mid;
            } else if (residual > 0.0f) {
                hi = mid;
            } else {
                break;
            }
        }
        param = (lo + hi) * 0.5f;
    }
    if (outValue) {
        f32 startHandleTerm = startHandleValue * 3.0f;
        f32 endHandleTerm = endHandleValue * 3.0f;
        coeff[3] = startValue;
        coeff[0] = startHandleTerm - startValue - endHandleTerm + endValue;
        coeff[1] = startValue * 3.0f - startHandleValue * 6.0f + endHandleTerm;
        coeff[2] = startValue * -3.0f + startHandleTerm;
        *outValue = EvaluateCubic(coeff, param);
    }
    // The slope is the value's derivative over the time's.
    if (outSlope) {
        coeff[0] = startValue * -3.0f + startHandleValue * 9.0f - endHandleValue * 9.0f + endValue * 3.0f;
        coeff[1] = startValue * 6.0f - startHandleValue * 12.0f + endHandleValue * 6.0f;
        coeff[2] = startValue * -3.0f + startHandleValue * 3.0f;
        f32 valueRate = EvaluateParabola(coeff, param);
        f32 endTimeTangent = (duration - endHandleTime) * 3.0f;
        f32 startTimeTangent = startHandleTime * 3.0f;
        coeff[2] = startTimeTangent;
        coeff[0] = startTimeTangent * 3.0f - endTimeTangent * 3.0f + duration * 3.0f;
        coeff[1] = startTimeTangent * -4.0f + endTimeTangent * 2.0f;
        f32 timeRate = EvaluateParabola(coeff, param);
        *outSlope = valueRate * rateScale / timeRate;
    }
}

// Evaluates a cubic Hermite segment of a value curve, time into a segment of the given duration. Writes the
// value, the slope (scaled by rateScale) and the acceleration (by rateScale squared), each when given.
void EvaluateHermiteSegment(f32 duration, f32 time, f32 rateScale, f32 startValue, f32 startSlope, f32 endValue,
                            f32 endSlope, f32* outValue, f32* outSlope, f32* outAccel)
{
    f32 u = time / duration;
    f32 v = 1.0f - u;
    f32 span = endValue - startValue;
    if (outValue) {
        f32 uv = u * v;
        f32 vv = v * v;
        f32 uu = u * u;
        f32 uvv = uv * v;
        f32 vvv = vv * v;
        f32 uuv = uu * v;
        f32 uuu = uu * u;
        f32 startWeight = vvv + uvv * 3.0f;
        f32 endWeight = uuu + uuv * 3.0f;
        *outValue = startWeight * startValue + uvv * duration * startSlope - uuv * duration * endSlope + endWeight * endValue;
    }
    if (outSlope) {
        f32 spanTerm = u * (6.0f * v) / duration * span;
        f32 startTerm = (1.0f - u * (4.0f - 3.0f * u)) * startSlope;
        f32 endTerm = u * (-2.0f + 3.0f * u) * endSlope;
        *outSlope = (spanTerm + startTerm + endTerm) * rateScale;
    }
    if (outAccel) {
        f32 rateScaleSquared = rateScale * rateScale;
        f32 spanTerm = (6.0f - 12.0f * u) / (duration * duration) * span;
        f32 startTerm = (6.0f * u - 4.0f) / duration * startSlope;
        f32 endTerm = (6.0f * u - 2.0f) / duration * endSlope;
        *outAccel = (spanTerm + startTerm + endTerm) * rateScaleSquared;
    }
}

// The same for a segment of points, from p0 (tangent m0) to p1 (tangent m1).
void EvaluateHermiteVectorSegment(f32 duration, f32 time, f32 rateScale, const Vec4* p0, const Vec4* m0,
                                  const Vec4* p1, const Vec4* m1, Vec4* outPos, Vec4* outVel, Vec4* outAccel)
{
    Vec4 chord;
    f32 u = time / duration;
    f32 v = 1.0f - u;
    if (outPos) {
        f32 uv = u * v;
        f32 uu = u * u;
        f32 vv = v * v;
        f32 uvv = uv * v;
        f32 uuv = uu * v;
        f32 vvv = vv * v;
        Vu0::Q(*outPos) = Vu0::MulXSum4(Vu0::Q(*p0), Vu0::Scalar(vvv + uvv * 3.0f), Vu0::Q(*m0), Vu0::Scalar(uvv * duration),
                                     Vu0::Q(*m1), Vu0::Scalar(-uuv * duration), Vu0::Q(*p1), Vu0::Scalar(uu * u + uuv * 3.0f));
    }
    if (outVel) {
        Vu0::Q(chord) = Vu0::Sub(Vu0::Q(*p1), Vu0::Q(*p0));
        Vu0::Q(*outVel) = Vu0::MulXSum3(Vu0::Q(chord), Vu0::Scalar(u * (6.0f - u * 6.0f) / duration),
                                        Vu0::Q(*m0), Vu0::Scalar(1.0f - u * (4.0f - u * 3.0f)), Vu0::Q(*m1),
                                        Vu0::Scalar(u * (-2.0f + u * 3.0f)));
        Vu0::Q(*outVel) = Vu0::MulX(Vu0::Q(*outVel), Vu0::Scalar(rateScale));
    }
    if (outAccel) {
        Vu0::Q(chord) = Vu0::Sub(Vu0::Q(*p1), Vu0::Q(*p0));
        Vu0::Q(*outAccel) = Vu0::MulXSum3(Vu0::Q(chord), Vu0::Scalar((6.0f - u * 12.0f) / duration),
                                          Vu0::Q(*m0), Vu0::Scalar(u * 6.0f - 4.0f), Vu0::Q(*m1),
                                          Vu0::Scalar(u * 6.0f - 2.0f));
        Vu0::Q(*outAccel) = Vu0::MulX(Vu0::Q(*outAccel), Vu0::Scalar(rateScale * rateScale / duration));
    }
}

// Makes axis unit length in place, or fallback when it is shorter than 0.0001; returns its length.
static inline f32 NormalizeAxis(Vec4& axis, const Vec4& fallback)
{
    u128 length = Vu0::Length(Vu0::Q(axis));
    if (Vu0::ToFpuFloat(length) < 0.0001f) {
        axis = fallback;
    } else {
        Vu0::Q(axis) = Vu0::DivX(Vu0::Q(axis), length);
    }
    return Vu0::ToFpuFloat(length);
}

// Blends from rotation `from` to rotation `to`, with the angular velocities fromSpin and toSpin at the ends,
// time into a blend of the given duration: the rotation, and its angular velocity scaled by rateScale, each
// when given; no angular acceleration is worked out. Each end is turned about its own spin axis by its
// tangent's Hermite weight, and then the turn left between the two is taken by the end's weight.
void BlendRotationsWithSpin(f32 duration, f32 time, f32 rateScale, Mat3* from, const Vec4* fromSpin, Mat3* to,
                            const Vec4* toSpin, Mat3* outRotation, Vec4* outSpin, Vec4* outSpinAccel)
{
    f32 u = time / duration;
    f32 v = 1.0f - u;
    if (outRotation) {
        Vec4 axis;
        Mat3 fromTurned;
        Mat3 toTurned;
        Mat3 turn;
        f32 uu = u * u;
        f32 uv = u * v;
        f32 uuu = uu * u;
        f32 uuv = uu * v;
        f32 uvv = uv * v;
        axis = *fromSpin;
        f32 spinRate = NormalizeAxis(axis, g_unitZVector);
        BuildAxisAngleMatrix(&axis, uvv * duration * spinRate, &turn);
        fromTurned = MulRotation(turn, *from);
        axis = *toSpin;
        spinRate = NormalizeAxis(axis, g_unitZVector);
        BuildAxisAngleMatrix(&axis, -uuv * duration * spinRate, &turn);
        toTurned = MulRotation(turn, *to);
        ComputeTurnBetweenRotations(&fromTurned, &toTurned, &turn);
        f32 angle;
        ConvertMatrixToAxisAngle(&turn, &angle, &axis);
        // Bug: the end's weight is 3 u^2 v + u^3; the duration has no place in it. The blend still starts at
        // `from` and ends at `to`.
        BuildAxisAngleMatrix(&axis, angle * (uuv * (3.0f - duration) + uuu), &turn);
        *outRotation = MulRotation(turn, fromTurned);
    }
    if (outSpin) {
        Mat3 between;
        Vec4 axis;
        f32 angle;
        ComputeTurnBetweenRotations(from, to, &between);
        ConvertMatrixToAxisAngle(&between, &angle, &axis);
        f32 betweenWeight = angle * u * (6.0f - u * 6.0f) / duration;
        f32 fromSpinWeight = 1.0f - u * (4.0f - u * 3.0f);
        f32 toSpinWeight = u * (-2.0f + u * 3.0f);
        Vu0::Q(*outSpin) = Vu0::MulXSum3(Vu0::Vec::Of(axis), Vu0::Vec::Scalar(betweenWeight),
                                         Vu0::Vec::Of(*fromSpin), Vu0::Vec::Scalar(fromSpinWeight),
                                         Vu0::Vec::Of(*toSpin), Vu0::Vec::Scalar(toSpinWeight)).q;
        Vu0::Q(*outSpin) = Vu0::MulX(Vu0::Vec::Of(*outSpin), Vu0::Vec::Scalar(rateScale)).q;
    }
}

// The points of a Hermite segment at count evenly spaced times, from start to end inclusive.
void SampleHermiteSegment(f32 duration, const Vec4* p0, const Vec4* m0, const Vec4* p1, const Vec4* m1, s32 count,
                       Vec4* out, f32 start, f32 end)
{
    f32 step = (end - start) / (f32)(count - 1);
    f32 time = start;
    for (s32 i = 0; i < count; i++) {
        EvaluateHermiteVectorSegment(duration, time, 1.0f, p0, m0, p1, m1, &out[i], NULL, NULL);
        time += step;
    }
}

// The length of a Hermite segment from its start to time end, along CURVE_LENGTH_SAMPLES points of it.
f32 MeasureHermiteSegmentLength(const Vec4* p0, const Vec4* m0, const Vec4* p1, const Vec4* m1, f32 duration, f32 end)
{
    Vec4 points[CURVE_LENGTH_SAMPLES];
    SampleHermiteSegment(duration, p0, m0, p1, m1, CURVE_LENGTH_SAMPLES, points, 0.0f, end);
    return MeasurePolylineLength(CURVE_LENGTH_SAMPLES, points, NULL);
}

// The most Hermite segments FindShortestHermiteDuration takes, and the forbidden windows they give:
// two accelerations a segment, each against both signs of the limit.
#define MAX_TIMED_SEGMENTS 5
#define FORBIDDEN_WINDOWS_PER_SEGMENT 4

// The duration given, or fallback if it lies inside one of the forbidden windows. boundCount counts the
// windows' starts and ends.
static inline f32 AllowedDurationOr(const f32* windows, s32 boundCount, f32 duration, f32 fallback)
{
    for (s32 i = 0; i < boundCount; i += 2) {
        if (windows[i] + 1e-4f < duration && duration < windows[i + 1] - 1e-4f) {
            return fallback;
        }
    }
    return duration;
}

// The shortest duration that keeps the acceleration at both ends of every Hermite segment given within
// its limit. The variable arguments are a (segment, limit) pair per segment, the segment as four floats
// (start value, start slope, end value, end slope), and last the f32* the duration goes to.
// The acceleration at the start is (6 (p1 - p0) / T - 4 m0 - 2 m1) / T, and at the end its mirror image;
// setting either to +limit or -limit gives a quadratic in T whose two roots bound a forbidden window of T.
void FindShortestHermiteDuration(s32 segmentCount, ...)
{
    f32 windows[MAX_TIMED_SEGMENTS * FORBIDDEN_WINDOWS_PER_SEGMENT * 2];
    f32* windowEnd = windows;
    char* args = VA_START(segmentCount);
    s32 count;

    for (s32 i = 0; i < segmentCount; i++) {
        f32* segment = VA_ARG_WORD(args, f32*);
        f32 limit = (f32)VA_ARG_WORD(args, double);
        for (s32 test = 0; test < FORBIDDEN_WINDOWS_PER_SEGMENT; test++) {
            switch (test) {
            case 0:
                count = SolveQuadratic(limit, segment[1] * 4.0f + segment[3] * 2.0f,
                                       segment[0] * 6.0f - segment[2] * 6.0f, windowEnd);
                break;
            case 1:
                count = SolveQuadratic(-limit, segment[1] * 4.0f + segment[3] * 2.0f,
                                       segment[0] * 6.0f - segment[2] * 6.0f, windowEnd);
                break;
            case 2:
                count = SolveQuadratic(limit, segment[1] * -2.0f - segment[3] * 4.0f,
                                       segment[0] * -6.0f + segment[2] * 6.0f, windowEnd);
                break;
            case 3:
                count = SolveQuadratic(-limit, segment[1] * -2.0f - segment[3] * 4.0f,
                                       segment[0] * -6.0f + segment[2] * 6.0f, windowEnd);
                break;
            }
            if (count == 2) {
                f32 rootA = windowEnd[0];
                f32 rootB = windowEnd[1];
                if (rootB < rootA) {
                    windowEnd[0] = rootB;
                    windowEnd[1] = rootA;
                }
                windowEnd += 2;
            }
        }
    }
    count = windowEnd - windows;
    // The candidates are 0 and each window's end; the smallest one inside no other window wins.
    f32 shortest = F32_MAX;
    for (s32 cursor = -1; cursor < count; cursor += 2) {
        f32 candidate = cursor < 0 ? 0.0f : windows[cursor];
        if (shortest < candidate) {
            continue;
        }
        shortest = AllowedDurationOr(windows, count, candidate, shortest);
    }
    *VA_ARG_WORD(args, f32*) = shortest;
}
