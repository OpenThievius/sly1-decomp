// SPDX-License-Identifier: CC0-1.0
// 0x130168 to 0x130F48: the curve segment helpers (a Bezier segment solved for its parameter,
// Hermite segments of values and of vectors, two rotations blended with their spins, points
// sampled along a segment and its length, the earliest time within a set of curve limits). Built
// at -mvu0-use-vf0-vf30 (config/cflags.tsv), a threshold of 94 for loop.c, where placed_object.cpp
// before it takes the default (79).
// Evidence: FindEarliestTimeWithinCurveLimits's near miss comes within 6 lines of retail only at N = 29 to 31 (179
// lines at the default), while SampleAnimationFrameChain in placed_object.cpp matches only up to N = 25 and
// AccumulateFrameChain up to 21 (matching/docs/toolchain/loops.md, "The threshold by function"); the other
// functions here match at any N.
// Choice: no boundary signal shows the edge; the cut was decided on 2026-11-12 on the threshold
// evidence. By the data it could lie at any function start from 0x12E5D0 to 0x130C58 (.rodata
// from FindEarliestTimeWithinCurveLimits's FLT_MAX at 0x249C90, on 16 after RunSeekAnimationEvents's jump table; no .data,
// which placed_object.cpp's functions up to UpdateCodeChecksum alone read; no .bss), and N allows any
// start after SampleAnimationFrameChain. The calls bind nothing to FindEarliestTimeWithinCurveLimits (its one caller is
// SetObjectCyclerState, in another file); it is cut where the role changes, from the object helpers
// to the curves.
#include "common.h"
#include "asm_func.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "globals.h"
#include "functions/curve_segment.h"
#include "functions/matrix.h"
#include "functions/path_curve.h"
#include "functions/math_helpers.h"
#include "math_constants.h"

// One sampled point of a segment.
struct CurvePoint { Vec4 pos; };

// The points MeasureCurveSegmentLength samples along a segment.
#define CURVE_LENGTH_SAMPLES 20

extern "C" f32 ConvertDoubleToFloat(double x);

// Evaluates one cubic Bezier key segment of a value curve at a time into a segment of the given
// length (the handles' times are offsets from the segment's start). First it inverts the time
// polynomial by 16 bisection steps to find the curve parameter, then writes the value to outValue
// and the slope (value derivative times scale over the time derivative) to outSlope; either may
// be null. The scalar curves' evaluation calls it for their Bezier keys.
void SolveBezierSegment(f32 segmentLength, f32 time, f32 scale, f32 startValue, f32 startHandleTime, f32 startHandleValue, f32 endValue, f32 endHandleTime, f32 endHandleValue, f32* outValue, f32* outSlope, s32 unused)
{
    f32 coeff[4];
    f32 param;
    // The curve parameter for the time: the ends are taken as they are; otherwise bisect the
    // cubic of the time handles.
    if (time < 0.0001f) {
        param = 0.0f;
    } else if (segmentLength - time < 0.0001f) {
        param = 1.0f;
    } else {
        f32 endHandle3 = (segmentLength - endHandleTime) * 3.0f;
        f32 startHandle3 = startHandleTime * 3.0f;
        f32 lo = 0.0f;
        f32 hi = 1.0f;
        s32 step;
        coeff[2] = startHandle3;
        coeff[3] = -time;
        f32 leading = startHandle3 - endHandle3;
        f32 quadratic = endHandle3 - startHandle3;
        quadratic = quadratic - startHandle3;
        leading = leading + segmentLength;
        coeff[1] = quadratic;
        coeff[0] = leading;
        for (step = 0; step < 16; step++) {
            f32 mid = lo + 1.0f / (f32)(1 << (step + 1));
            f32 residual = mid * (mid * (mid * coeff[0] + coeff[1]) + coeff[2]) + coeff[3];
            if (residual < 0.0f) {
                lo = mid;
            } else if (0.0f < residual) {
                hi = mid;
            } else {
                break;
            }
        }
        param = (lo + hi) * 0.5f;
    }
    // The value: the cubic of the value handles at the parameter.
    if (outValue != 0) {
        f32 startValueHandle3 = startHandleValue * 3.0f;
        f32 endValueHandle3 = endHandleValue * 3.0f;
        coeff[3] = startValue;
        coeff[0] = startValueHandle3 - startValue - endValueHandle3 + endValue;
        coeff[1] = startValue * 3.0f - startHandleValue * 6.0f + endValueHandle3;
        coeff[2] = startValue * -3.0f + startValueHandle3;
        *outValue = param * (param * (param * coeff[0] + coeff[1]) + coeff[2]) + startValue;
    }
    // The slope: the value's derivative over the param's, scaled.
    if (outSlope != 0) {
        coeff[0] = startValue * -3.0f + startHandleValue * 9.0f - endHandleValue * 9.0f + endValue * 3.0f;
        coeff[1] = startValue * 6.0f - startHandleValue * 12.0f + endHandleValue * 6.0f;
        coeff[2] = startValue * -3.0f + startHandleValue * 3.0f;
        f32 valueRate = param * (param * coeff[0] + coeff[1]) + coeff[2];
        f32 endHandle3 = (segmentLength - endHandleTime) * 3.0f;
        f32 startHandle3 = startHandleTime * 3.0f;
        coeff[2] = startHandle3;
        coeff[0] = startHandle3 * 3.0f - endHandle3 * 3.0f + segmentLength * 3.0f;
        coeff[1] = startHandle3 * -4.0f + (endHandle3 + endHandle3);
        f32 timeRate = param * (param * coeff[0] + coeff[1]) + coeff[2];
        *outSlope = valueRate * scale / timeRate;
    }
}

// Evaluates one cubic Hermite segment of a scalar curve at a time into a segment of the given
// duration, from startValue (slope startSlope) to endValue (slope endSlope). Writes the value to
// outValue, the first derivative (times rateScale) to outVel and the second derivative (times
// rateScale squared) to outAccel; each may be null. u is the standard Hermite parameter (time over
// duration) and v = 1 - u; the products below are the Hermite basis' terms in them.
void EvaluateHermiteSegment(f32 duration, f32 time, f32 rateScale, f32 startValue, f32 startSlope, f32 endValue, f32 endSlope, f32* outValue, f32* outVel, f32* outAccel)
{
    f32 u = time / duration;
    f32 v = 1.0f - u;
    f32 span = endValue - startValue;
    // The value: the Hermite basis weights of the two values and the two slopes.
    if (outValue != 0) {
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
    // The rate of change, and below the second derivative, from the basis' derivatives.
    if (outVel != 0) {
        f32 spanTerm = (u * (6.0f * v)) / duration * span;
        f32 startTerm = (1.0f - (u * (4.0f - 3.0f * u))) * startSlope;
        f32 endSlopeFactor = 3.0f * u + -2.0f;
        f32 endTerm = (u * endSlopeFactor) * endSlope;
        *outVel = ((spanTerm + startTerm) + endTerm) * rateScale;
    }
    if (outAccel != 0) {
        f32 durationSquared = duration * duration;
        f32 rateScaleSquared = rateScale * rateScale;
        f32 spanTerm = (6.0f - 12.0f * u) / durationSquared * span;
        f32 startTerm = (6.0f * u - 4.0f) / duration * startSlope;
        f32 endTerm = (6.0f * u - 2.0f) / duration * endSlope;
        *outAccel = ((spanTerm + startTerm) + endTerm) * rateScaleSquared;
    }
}

// The cubic Hermite segment from p0 (tangent m0) to p1 (tangent m1) over duration, at time: the
// point into pos, the velocity (scaled by rateScale) into vel and the acceleration (by rateScale
// squared) into acc, each when given. u and w = 1 - u are the Hermite parameter and its
// complement, as in EvaluateHermiteSegment.
void EvaluateHermiteVectorSegment(f32 duration, f32 time, f32 rateScale, const Vec4* p0, const Vec4* m0, const Vec4* p1, const Vec4* m1, Vec4* pos, Vec4* vel, Vec4* acc)
{
    Vec4 chord;
    f32 u = time / duration;
    f32 w = 1.0f - u;
    if (pos != 0) {
        f32 uw = u * w;
        f32 uu = u * u;
        f32 ww = w * w;
        f32 uww = uw * w;
        f32 uuw = uu * w;
        f32 www = ww * w;
        Vu0::Q(*pos) = Vu0::MulXSum4(Vu0::Q(*p0), Vu0::Scalar(www + uww * 3.0f), Vu0::Q(*m0), Vu0::Scalar(uww * duration),
                                     Vu0::Q(*m1), Vu0::Scalar(-uuw * duration), Vu0::Q(*p1), Vu0::Scalar(uu * u + uuw * 3.0f));
    }
    if (vel != 0) {
        Vu0::Q(chord) = Vu0::Sub(Vu0::Q(*p1), Vu0::Q(*p0));
        Vu0::Q(*vel) = Vu0::MulXSum3(Vu0::Q(chord), Vu0::Scalar(u * (6.0f - u * 6.0f) / duration), Vu0::Q(*m0), Vu0::Scalar(1.0f - u * (4.0f - u * 3.0f)),
                               Vu0::Q(*m1), Vu0::Scalar(u * (u * 3.0f + -2.0f)));
        Vu0::Q(*vel) = Vu0::MulX(Vu0::Q(*vel), Vu0::Scalar(rateScale));
    }
    if (acc != 0) {
        Vu0::Q(chord) = Vu0::Sub(Vu0::Q(*p1), Vu0::Q(*p0));
        Vu0::Q(*acc) = Vu0::MulXSum3(Vu0::Q(chord), Vu0::Scalar((6.0f - u * 12.0f) / duration), Vu0::Q(*m0), Vu0::Scalar(u * 6.0f - 4.0f),
                               Vu0::Q(*m1), Vu0::Scalar(u * 6.0f - 2.0f));
        Vu0::Q(*acc) = Vu0::MulX(Vu0::Q(*acc), Vu0::Scalar(rateScale * rateScale / duration));
    }
}

// axis made unit length where it is, or fallback when shorter than 0.0001: its length.
static inline f32 NormalizeAxis(Vec4& axis, const Vec4& fallback)
{
    u128 length = Vu0::Length(Vu0::Q(axis));
    if (Vu0::ToFloatMoved(length) < 0.0001f) {
        axis = fallback;
    } else {
        Vu0::Q(axis) = Vu0::DivX(Vu0::Q(axis), length);
    }
    return Vu0::ToFloatMoved(length);
}

// Blends from rotation `from` to rotation `to` over duration seconds, at time, with angular
// velocities fromSpin and toSpin at the ends (a cubic Hermite blend of orientation). Writes the
// interpolated rotation to outRotation and its angular velocity (scaled by rateScale) to outSpin;
// either may be null. Used for the player's path moves and for a pose source's timed blend
// (ApplyPoseSourceRotation, POSE_SOURCE_MODE_TIMED_BLEND: duration is the time left to the blend's
// end and time the frame step, so each frame takes the first step of a new segment).
// With u = time / duration and v = 1 - u, the Hermite basis weights of the end tangents are
// u v^2 and -u^2 v (times duration), which turn each end about its own spin axis.
void BlendRotationsWithSpin(f32 duration, f32 time, f32 rateScale, Mat3* from, const Vec4* fromSpin, Mat3* to, const Vec4* toSpin, Mat3* outRotation, Vec4* outSpin,
                            s32 unused)
{
    f32 u = time / duration;
    f32 v = 1.0f - u;
    // The rotation: each end turned along its own spin, then the turn between the two blended in
    // by the basis. A cubic Hermite's end weight is 3u^2 - 2u^3 = 3 u^2 v + u^3; retail's factor is
    // (3 - duration) u^2 v + u^3, the duration in seconds where the 3 stands. It is still 0 at
    // u = 0 and 1 at u = 1, so the blend begins at `from` and ends at `to`; in between it is the
    // Hermite curve only for a duration of 0, and for a duration over 3 s it first turns back.
    if (outRotation != 0) {
        Vec4 axis;
        Mat3 fromTurned;
        Mat3 toTurned;
        Mat3 turn;
        f32 uu = u * u;
        f32 uv = u * v;
        f32 uuu = uu * u;
        f32 uuv = uu * v;
        f32 uvv = uv * v;
        f32 spinRate;
        Vu0::Q(axis) = Vu0::Q(*fromSpin);
        spinRate = NormalizeAxis(axis, g_unitZVector);
        BuildAxisAngleMatrix(&axis, uvv * duration * spinRate, &turn);
        MulRotationRowsX(&fromTurned, turn, *from);
        Vu0::Q(axis) = Vu0::Q(*toSpin);
        spinRate = NormalizeAxis(axis, g_unitZVector);
        BuildAxisAngleMatrix(&axis, -uuv * duration * spinRate, &turn);
        MulRotationRowsX(&toTurned, turn, *to);
        MultiplyTransposedByMatrix3x3(&fromTurned, &toTurned, &turn);
        f32 angle;
        MatrixToAxisAngle(&turn, &angle, &axis);
        BuildAxisAngleMatrix(&axis, angle * (uuv * (3.0f - duration) + uuu), &turn);
        MulRotationRowsX(outRotation, turn, fromTurned);
    }
    // The spin: the basis' derivatives over the turn from a to b and the two end spins.
    if (outSpin != 0) {
        Mat3 between;
        Vec4 axis;
        f32 angle;
        MultiplyTransposedByMatrix3x3(from, to, &between);
        MatrixToAxisAngle(&between, &angle, &axis);
        f32 betweenWeight = angle * u * (6.0f - u * 6.0f) / duration;
        f32 fromSpinWeight = 1.0f - u * (4.0f - u * 3.0f);
        f32 toSpinWeight = u * (u * 3.0f + -2.0f);
        Vu0::Q(*outSpin) = Vu0::MulXSum3(Vu0::Vec::Of(axis), Vu0::Vec::Scalar(betweenWeight), Vu0::Vec::Of(*fromSpin), Vu0::Vec::Scalar(fromSpinWeight),
                                      Vu0::Vec::Of(*toSpin), Vu0::Vec::Scalar(toSpinWeight)).q;
        Vu0::Q(*outSpin) = Vu0::MulX(Vu0::Vec::Of(*outSpin), Vu0::Vec::Scalar(rateScale)).q;
    }
}

// Samples a Hermite vector segment (points p0 and p1 with tangents m0 and m1, length duration) at count
// evenly spaced times from start to end inclusive, writing the positions to out. Used to build the
// 20-point polyline of a path curve segment.
void SampleCurvePoints(f32 duration, const Vec4* p0, const Vec4* m0, const Vec4* p1, const Vec4* m1, s32 count,
                       CurvePoint* out, f32 start, f32 end)
{
    f32 step = (end - start) / (f32)(count - 1);
    f32 time = start;
    s32 i;
    for (i = 0; i < count; i++) {
        EvaluateHermiteVectorSegment(duration, time, 1.0f, p0, m0, p1, m1, &out[i].pos, 0, 0);
        time += step;
    }
}

// The length of one Hermite segment (points p0 and p1 with tangents m0 and m1) from its start to
// time end, by summing the lengths of 20 sampled chords (CURVE_LENGTH_SAMPLES).
f32 MeasureCurveSegmentLength(const Vec4* p0, const Vec4* m0, const Vec4* p1, const Vec4* m1, f32 duration, f32 end)
{
    CurvePoint points[CURVE_LENGTH_SAMPLES];
    SampleCurvePoints(duration, p0, m0, p1, m1, CURVE_LENGTH_SAMPLES, points, 0.0f, end);
    return AccumulateSegmentLengths(CURVE_LENGTH_SAMPLES, points, 0);
}

// The search's start, a statement macro: how many window ends there are, and the cursor before
// the first. It is the original's run-once loop: its loop notes make flow count the count's
// references at loop depth 2 and keep the next insn behind it, which is retail's block after the
// loops, and no other form gives it (matching/docs/toolchain/loops.md, "Where a loop's notes count").
// The maintainer judged a macro of this form plausible for this function on 2026-11-13.
#define BEGIN_WINDOW_SCAN(count, cursor, end, base) do { (count) = (end) - (base); (cursor) = -1; } while (0)

// The earliest time from 0 on outside every window the given curves spend beyond their limits:
// for each (coefficients, scale) pair of the variable arguments, the roots of four quadratics in
// the coefficients, kept as ordered windows; then the smallest of 0 and the windows' ends that no
// window covers, stored through the last argument. SetObjectCyclerState calls it.
void FindEarliestTimeWithinCurveLimits(s32 curveCount, ...)
{
    f32 windows[40];
    f32* windowEnd = windows;
    char* args = (char*)__builtin_next_arg(curveCount) - 56;
    s32 i;
    s32 j;
    s32 count;
    s32 cursor;

    // Each curve's four limit quadratics (two slopes, each against +scale and -scale); each pair
    // of roots is a window outside the limits, kept in order. The arguments are read as va_arg
    // does, 8 bytes each.
    for (i = 0; i < curveCount; i++) {
        f32* coeff = *(f32**)((args += 8) - 8);
        f32 scale = ConvertDoubleToFloat(*(double*)((args += 8) - 8));
        for (j = 0; j < 4; j++) {
            switch (j) {
            case 0:
                count = SolveQuadratic(scale, coeff[1] * 4.0f + coeff[3] * 2.0f, coeff[0] * 6.0f - coeff[2] * 6.0f, windowEnd);
                break;
            case 1:
                count = SolveQuadratic(-scale, coeff[1] * 4.0f + coeff[3] * 2.0f, coeff[0] * 6.0f - coeff[2] * 6.0f, windowEnd);
                break;
            case 2:
                count = SolveQuadratic(scale, coeff[1] * -2.0f - coeff[3] * 4.0f, coeff[0] * -6.0f + coeff[2] * 6.0f, windowEnd);
                break;
            case 3:
                count = SolveQuadratic(-scale, coeff[1] * -2.0f - coeff[3] * 4.0f, coeff[0] * -6.0f + coeff[2] * 6.0f, windowEnd);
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
    BEGIN_WINDOW_SCAN(count, cursor, windowEnd, windows);
    // The smallest candidate, 0 or a window's end, that no window covers.
    f32 earliest = F32_MAX;
next:
    if (cursor < count) {
        f32 candidate = cursor < 0 ? 0.0f : windows[cursor];
        cursor += 2;
        if (earliest < candidate)
            goto next;
        s32 window;
        for (window = 0; window < count; window += 2) {
            if (windows[window] + 1e-4f < candidate && candidate < windows[window + 1] - 1e-4f)
                goto next;
        }
        earliest = candidate;
        goto next;
    }
    **(f32**)((args += 8) - 8) = earliest;
}
