// SPDX-License-Identifier: CC0-1.0
// 0x130168 to 0x130F48: the curve segment helpers (a Bezier segment solved for its parameter,
// Hermite segments of values and of vectors, two rotations blended with their spins, points
// sampled along a segment and its length, the earliest time within a set of curve limits). Built
// at -mvu0-use-vf0-vf30 (config/cflags.tsv), a threshold of 94 for loop.c, where placed_object.cpp
// before it takes the default (79).
// Evidence: FindEarliestTimeWithinCurveLimits's near miss comes within 6 lines of retail only at N = 29 to 31 (179
// lines at the default), while SampleAnimationFrameChain in placed_object.cpp matches only up to N = 25 and
// AccumulateFrameChain up to 21 (docs/toolchain/loops.md, "The threshold by function"); the other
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
#include "functions/warp_menu.h"

struct CurvePoint { u8 pad0[16]; };

extern "C" f32 ConvertDoubleToFloat(double x);

// Evaluates one cubic Bezier key segment of a value curve at time diff within a segment of length
// delta. First it inverts the time polynomial by 16 bisection steps to find the curve parameter,
// then writes the value to outF and the slope (value derivative times scale over the time
// derivative) to outI; either may be null.
void SolveBezierSegment(f32 delta, f32 diff, f32 scale, f32 startValue, f32 startHandleTime, f32 startHandleValue, f32 endValue, f32 endHandleTime, f32 endHandleValue, f32* outF, f32* outI, s32 zero)
{
    f32 c[4];
    // The curve parameter for the time: the ends are taken as they are; otherwise bisect the
    // cubic of the time handles.
    if (diff < 0.0001f) {
        diff = 0.0f;
    } else if (delta - diff < 0.0001f) {
        diff = 1.0f;
    } else {
        f32 d3 = (delta - endHandleTime) * 3.0f;
        f32 g3 = startHandleTime * 3.0f;
        f32 lo = 0.0f;
        f32 hi = 1.0f;
        s32 k = 0;
        c[2] = g3;
        c[3] = -diff;
        f32 a = g3 - d3;
        f32 b = d3 - g3;
        b = b - g3;
        a = a + delta;
        c[1] = b;
        c[0] = a;
        do {
            f32 m = lo + 1.0f / (f32)(1 << (k + 1));
            f32 v = m * (m * (m * c[0] + c[1]) + c[2]) + c[3];
            if (v < 0.0f) {
                lo = m;
            } else if (0.0f < v) {
                hi = m;
            } else {
                break;
            }
        } while (++k < 16);
        diff = (lo + hi) * 0.5f;
    }
    // The value: the cubic of the value handles at the parameter.
    if (outF != 0) {
        f32 startHandle3 = startHandleValue * 3.0f;
        f32 endHandle3 = endHandleValue * 3.0f;
        c[3] = startValue;
        c[0] = startHandle3 - startValue - endHandle3 + endValue;
        c[1] = startValue * 3.0f - startHandleValue * 6.0f + endHandle3;
        c[2] = startValue * -3.0f + startHandle3;
        *outF = diff * (diff * (diff * c[0] + c[1]) + c[2]) + startValue;
    }
    // The slope: the value's derivative over the time's, scaled.
    if (outI != 0) {
        c[0] = startValue * -3.0f + startHandleValue * 9.0f - endHandleValue * 9.0f + endValue * 3.0f;
        c[1] = startValue * 6.0f - startHandleValue * 12.0f + endHandleValue * 6.0f;
        c[2] = startValue * -3.0f + startHandleValue * 3.0f;
        f32 num = diff * (diff * c[0] + c[1]) + c[2];
        f32 d3 = (delta - endHandleTime) * 3.0f;
        f32 g3 = startHandleTime * 3.0f;
        c[2] = g3;
        c[0] = g3 * 3.0f - d3 * 3.0f + delta * 3.0f;
        c[1] = g3 * -4.0f + (d3 + d3);
        f32 den = diff * (diff * c[0] + c[1]) + c[2];
        *outI = num * scale / den;
    }
}

// Evaluates one cubic Hermite segment of a scalar curve at time t of a segment of length dur,
// between values a and c with slopes b and dd. Writes the value to outValue, the first derivative
// (times e) to outVel and the second derivative (times e squared) to outAccel; each may be null.
void EvaluateHermiteSegment(f32 dur, f32 t, f32 e, f32 a, f32 b, f32 c, f32 dd, f32* outValue, f32* outVel, f32* outAccel)
{
    f32 u = t / dur;
    f32 v = 1.0f - u;
    f32 span = c - a;
    // The value: the Hermite basis weights of the two values and the two slopes.
    if (outValue != 0) {
        f32 uv = u * v;
        f32 vv = v * v;
        f32 uu = u * u;
        f32 uvv = uv * v;
        f32 vvv = vv * v;
        f32 uuv = uu * v;
        f32 uvv3 = uvv * 3.0f;
        f32 uvd = uvv * dur;
        f32 uuv3 = uuv * 3.0f;
        f32 startWeight = vvv + uvv3;
        f32 uuu = uu * u;
        f32 p2b = uvd * b;
        f32 p1a = startWeight * a;
        f32 q = uuv * dur;
        f32 endWeight = uuu + uuv3;
        f32 s = p1a + p2b;
        f32 qd = q * dd;
        f32 endPart = endWeight * c;
        f32 r = s - qd;
        *outValue = r + endPart;
    }
    // The rate of change, and below the second derivative, from the basis' derivatives.
    if (outVel != 0) {
        f32 spanTerm = (u * (6.0f * v)) / dur * span;
        f32 startTerm = (1.0f - (u * (4.0f - 3.0f * u))) * b;
        f32 w2 = 3.0f * u + -2.0f;
        f32 endTerm = (u * w2) * dd;
        *outVel = ((spanTerm + startTerm) + endTerm) * e;
    }
    if (outAccel != 0) {
        f32 dd2 = dur * dur;
        f32 ee = e * e;
        f32 spanTerm = (6.0f - 12.0f * u) / dd2 * span;
        f32 startTerm = (6.0f * u - 4.0f) / dur * b;
        f32 endTerm = (6.0f * u - 2.0f) / dur * dd;
        *outAccel = ((spanTerm + startTerm) + endTerm) * ee;
    }
}

// The cubic Hermite segment from p0 (tangent m0) to p1 (tangent m1) over dur, at time t: the
// point into pos, the velocity (scaled by k) into vel and the acceleration (by k squared)
// into acc, each when given.
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
void EvaluateHermiteVectorSegment(f32 dur, f32 t, f32 k, const Vec4* p0, const Vec4* m0, const Vec4* p1, const Vec4* m1, Vec4* pos, Vec4* vel, Vec4* acc)
{
    Vec4 d;
    f32 u = t / dur;
    f32 w = 1.0f - u;
    if (pos != 0) {
        f32 uw = u * w;
        f32 uu = u * u;
        f32 ww = w * w;
        f32 uww = uw * w;
        f32 uuw = uu * w;
        f32 www = ww * w;
        Vu0::Q(*pos) = Vu0::MulXSum4(Vu0::Q(*p0), Vu0::Scalar(www + uww * 3.0f), Vu0::Q(*m0), Vu0::Scalar(uww * dur),
                                     Vu0::Q(*m1), Vu0::Scalar(-uuw * dur), Vu0::Q(*p1), Vu0::Scalar(uu * u + uuw * 3.0f));
    }
    if (vel != 0) {
        Vu0::Q(d) = Vu0::Sub(Vu0::Q(*p1), Vu0::Q(*p0));
        Vu0::Q(*vel) = Vu0::MulXSum3(Vu0::Q(d), Vu0::Scalar(u * (6.0f - u * 6.0f) / dur), Vu0::Q(*m0), Vu0::Scalar(1.0f - u * (4.0f - u * 3.0f)),
                               Vu0::Q(*m1), Vu0::Scalar(u * (u * 3.0f + -2.0f)));
        Vu0::Q(*vel) = Vu0::MulX(Vu0::Q(*vel), Vu0::Scalar(k));
    }
    if (acc != 0) {
        Vu0::Q(d) = Vu0::Sub(Vu0::Q(*p1), Vu0::Q(*p0));
        Vu0::Q(*acc) = Vu0::MulXSum3(Vu0::Q(d), Vu0::Scalar((6.0f - u * 12.0f) / dur), Vu0::Q(*m0), Vu0::Scalar(u * 6.0f - 4.0f),
                               Vu0::Q(*m1), Vu0::Scalar(u * 6.0f - 2.0f));
        Vu0::Q(*acc) = Vu0::MulX(Vu0::Q(*acc), Vu0::Scalar(k * k / dur));
    }
}

// v made unit length where it is, or fallback when shorter than 0.0001: its length.
static inline f32 NormalizeAxis(Vec4& v, const Vec4& fallback)
{
    u128 len = Vu0::Length(Vu0::Q(v));
    if (Vu0::ToFloatMoved(len) < 0.0001f) {
        v = fallback;
    } else {
        Vu0::Q(v) = Vu0::DivX(Vu0::Q(v), len);
    }
    return Vu0::ToFloatMoved(len);
}

// Blends from rotation a to rotation b over dur seconds, at time t, with angular velocities wa and
// wb at the ends (a cubic Hermite blend of orientation). Writes the interpolated rotation to out
// and its angular velocity (scaled by e) to outW; either may be null. Used for the player's path
// moves and the pose source's link blends.
void BlendRotationsWithSpin(f32 dur, f32 t, f32 e, Mat3* a, const Vec4* wa, Mat3* b, const Vec4* wb, Mat3* out, Vec4* outW,
                            s32 unused6)
{
    f32 u = t / dur;
    f32 v = 1.0f - u;
    // The rotation: each end turned along its own spin, then the turn between the two blended in
    // by the basis.
    if (out != 0) {
        Vec4 axis;
        Mat3 m1;
        Mat3 m2;
        Mat3 rot;
        f32 uu = u * u;
        f32 uv = u * v;
        f32 uuu = uu * u;
        f32 uuv = uu * v;
        f32 uvv = uv * v;
        f32 len;
        Vu0::Q(axis) = Vu0::Q(*wa);
        len = NormalizeAxis(axis, g_unitZVector);
        BuildAxisAngleMatrix(&axis, uvv * dur * len, &rot);
        MulRotationRowsX(&m1, rot, *a);
        Vu0::Q(axis) = Vu0::Q(*wb);
        len = NormalizeAxis(axis, g_unitZVector);
        BuildAxisAngleMatrix(&axis, -uuv * dur * len, &rot);
        MulRotationRowsX(&m2, rot, *b);
        MultiplyMatrices3x3(&m1, &m2, &rot);
        f32 angle;
        MatrixToAxisAngle(&rot, &angle, &axis);
        BuildAxisAngleMatrix(&axis, angle * (uuv * (3.0f - dur) + uuu), &rot);
        MulRotationRowsX(out, rot, m1);
    }
    // The spin: the basis' derivatives over the turn from a to b and the two end spins.
    if (outW != 0) {
        Mat3 d;
        Vec4 axis;
        f32 angle;
        MultiplyMatrices3x3(a, b, &d);
        MatrixToAxisAngle(&d, &angle, &axis);
        f32 w1 = angle * u * (6.0f - u * 6.0f) / dur;
        f32 w2 = 1.0f - u * (4.0f - u * 3.0f);
        f32 w3 = u * (u * 3.0f + -2.0f);
        Vu0::Q(*outW) = Vu0::MulXSum3(Vu0::Vec::Of(axis), Vu0::Vec::Scalar(w1), Vu0::Vec::Of(*wa), Vu0::Vec::Scalar(w2),
                                      Vu0::Vec::Of(*wb), Vu0::Vec::Scalar(w3)).q;
        Vu0::Q(*outW) = Vu0::MulX(Vu0::Vec::Of(*outW), Vu0::Vec::Scalar(e)).q;
    }
}

// Samples a Hermite vector segment (points p0 and p1 with tangents m0 and m1, length dur) at count
// evenly spaced times from start to end inclusive, writing the positions to out. Used to build the
// 20-point polyline of a path curve segment.
void SampleCurvePoints(f32 dur, const Vec4* p0, const Vec4* m0, const Vec4* p1, const Vec4* m1, s32 count,
                       CurvePoint* out, f32 start, f32 end)
{
    f32 step = (end - start) / (f32)(count - 1);
    f32 cur = start;
    s32 i;
    for (i = 0; i < count; i++) {
        EvaluateHermiteVectorSegment(dur, cur, 1.0f, p0, m0, p1, m1, (Vec4*)(out + i), 0, 0);
        cur += step;
    }
}

// The length of one Hermite segment (points p0 and p1 with tangents m0 and m1) from its start to
// time end, by summing the lengths of 20 sampled chords.
f32 MeasureCurveSegmentLength(const Vec4* p0, const Vec4* m0, const Vec4* p1, const Vec4* m1, f32 dur, f32 end)
{
    CurvePoint buf[20];
    SampleCurvePoints(dur, p0, m0, p1, m1, 20, buf, 0.0f, end);
    return AccumulateSegmentLengths(20, buf, 0);
}

// The search's start, a statement macro: how many window ends there are, and the cursor before
// the first. It is the original's run-once loop: its loop notes make flow count the count's
// references at loop depth 2 and keep the next insn behind it, which is retail's block after the
// loops, and no other form gives it (docs/toolchain/loops.md, "Where a loop's notes count").
// The maintainer judged a macro of this form plausible for this function on 2026-11-13.
#define BEGIN_WINDOW_SCAN(count, cursor, end, base) do { (count) = (end) - (base); (cursor) = -1; } while (0)

// The earliest time from 0 on outside every window the given curves spend beyond their limits:
// for each (coefficients, scale) pair, the roots of four quadratics in the coefficients, kept
// as ordered windows; then the smallest of 0 and the windows' ends that no window covers.
void FindEarliestTimeWithinCurveLimits(s32 n, ...)
{
    f32 windows[40];
    f32* w = windows;
    char* ap = (char*)__builtin_next_arg(n) - 56;
    s32 i;
    s32 j;
    s32 found;
    s32 k;

    // Each curve's four limit quadratics; each pair of roots is a window outside the limits,
    // kept in order.
    for (i = 0; i < n; i++) {
        f32* c = *(f32**)((ap += 8) - 8);
        f32 t = ConvertDoubleToFloat(*(double*)((ap += 8) - 8));
        for (j = 0; j < 4; j++) {
            switch (j) {
            case 0:
                found = SolveQuadratic(t, c[1] * 4.0f + c[3] * 2.0f, c[0] * 6.0f - c[2] * 6.0f, w);
                break;
            case 1:
                found = SolveQuadratic(-t, c[1] * 4.0f + c[3] * 2.0f, c[0] * 6.0f - c[2] * 6.0f, w);
                break;
            case 2:
                found = SolveQuadratic(t, c[1] * -2.0f - c[3] * 4.0f, c[0] * -6.0f + c[2] * 6.0f, w);
                break;
            case 3:
                found = SolveQuadratic(-t, c[1] * -2.0f - c[3] * 4.0f, c[0] * -6.0f + c[2] * 6.0f, w);
                break;
            }
            if (found == 2) {
                f32 a = w[0];
                f32 b = w[1];
                if (b < a) {
                    w[0] = b;
                    w[1] = a;
                }
                w += 2;
            }
        }
    }
    BEGIN_WINDOW_SCAN(found, k, w, windows);
    // The smallest candidate, 0 or a window's end, that no window covers.
    f32 best = 3.4028234663852886e+38f;
next:
    if (k < found) {
        f32 x = k < 0 ? 0.0f : windows[k];
        k += 2;
        if (best < x)
            goto next;
        s32 m;
        for (m = 0; m < found; m += 2) {
            if (windows[m] + 1e-4f < x && x < windows[m + 1] - 1e-4f)
                goto next;
        }
        best = x;
        goto next;
    }
    **(f32**)((ap += 8) - 8) = best;
}
