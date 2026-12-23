// SPDX-License-Identifier: CC0-1.0
// Scalars: angles, approaches to a target under a ramp, random numbers, quadratics, sine and cosine,
// truncation, ranges and the search for a minimum.
#include "common.h"
#include "minimum_fn.h"
#include "fpu.h"
#include "ramp_profile.h"
#include "value_range.h"
#include "shapes.h"
#include "mul_rotation.h"
#include "functions/matrix.h"
#include "functions/random.h"
#include "functions/math_helpers.h"
#include "functions/float_remainder.h"
#include "functions/global_tables.h"
#include "functions/logarithm.h"
#include "double_bits.h"
#include "math_constants.h"
#include "libm.h"
#include "scalar_math.h"
#include "float_bits.h"

// The quadratic curves that are 0 and 1 all along.
PaddedQuadratic g_zeroCurve = { { 0 } };
PaddedQuadratic g_constantOneCurve = { { 1.0f, 0.0f, 0.0f } };
ValueRange g_unitRange = { 0.0f, 1.0f };
ValueRange g_signedUnitRange = { -1.0f, 1.0f };

// Brings an angle into -pi..pi (unchanged when already inside).
f32 WrapAngle(f32 angle)
{
    if (angle < -PI || angle > PI) {
        angle = WrapModulo(angle + PI, TWO_PI) - PI;
    }
    return angle;
}

// Limits value to -limit..limit.
f32 ClampToMagnitude(f32 value, f32 limit)
{
    f32 clamped = value;
    if (limit < clamped) {
        clamped = limit;
    } else {
        limit = -limit;
        if (clamped < limit) {
            clamped = limit;
        }
    }
    return clamped;
}

// Moves a value toward a target for dt seconds: at maxSpeed, slowing evenly to endSpeed over the last
// rampTime seconds. Returns the new value, and stores the velocity it ends with in outVelocity (optional).
//
// With s seconds to go inside the ramp, the speed is endSpeed + (maxSpeed - endSpeed) s / rampTime and the
// distance to go endSpeed s + (maxSpeed - endSpeed) s^2 / (2 rampTime).
f32 ApproachValueWithRamp(f32 value, f32 target, f32 dt, RampProfileHead* ramp, f32* outVelocity)
{
    f32 roots[4];
    s32 below = 0;
    f32 distance = value - target;
    f32 velocity;       // toward the target, so negative
    f32 remaining;
    f32 timeToGo;
    if (distance < 0.0f) {
        below = 1;
        distance = -distance;
    }
    // Beyond the ramp: cruise at maxSpeed, stopping short if the time runs out first.
    f32 rampDistance = (ramp->endSpeed + ramp->maxSpeed) * ramp->rampTime * 0.5f;
    if (rampDistance <= distance) {
        f32 cruiseTime = (distance - rampDistance) / ramp->maxSpeed;
        if (dt <= cruiseTime) {
            remaining = distance - ramp->maxSpeed * dt;
            velocity = -ramp->maxSpeed;
            goto done;
        }
        dt -= cruiseTime;
        distance = rampDistance;
    }
    // Inside the ramp: solve for the time to go from here, step dt along it, and read the
    // distance and speed left at that point (none, at endSpeed, once it arrives).
    SolveQuadratic((ramp->maxSpeed - ramp->endSpeed) / (2.0f * ramp->rampTime), ramp->endSpeed, -distance, roots);
    timeToGo = roots[0] - dt;
    if (timeToGo > 0.0f) {
        remaining = (ramp->maxSpeed - ramp->endSpeed) * timeToGo * timeToGo / (2.0f * ramp->rampTime) + ramp->endSpeed * timeToGo;
        velocity = -(ramp->endSpeed + (ramp->maxSpeed - ramp->endSpeed) * timeToGo / ramp->rampTime);
    } else {
        velocity = -ramp->endSpeed;
        remaining = 0.0f;
    }
done:
    // Back to the value's side of the target.
    if (below) {
        remaining = target - remaining;
        if (outVelocity) {
            *outVelocity = -velocity;
        }
    } else {
        remaining += target;
        if (outVelocity) {
            *outVelocity = velocity;
        }
    }
    return remaining;
}

// ApproachValueWithRamp for a value moving at velocity, which changes by maxAccel a second at most (0 for no
// limit).
f32 ApproachValueLimitingAcceleration(f32 value, f32 velocity, f32 target, f32 dt, RampProfile* ramp, f32* outVelocity)
{
    f32 newVelocity;
    f32 result = ApproachValueWithRamp(value, target, dt, &ramp->ramp, &newVelocity);
    f32 maxAccel = ramp->maxAccel;
    if (maxAccel > 0.0f) {
        f32 highest = velocity + maxAccel * dt;
        f32 lowest = velocity - maxAccel * dt;
        // value + v dt +- a dt^2 / 2
        if (highest < newVelocity) {
            newVelocity = highest;
            result = value + velocity * dt + (maxAccel * (dt * 0.5f)) * dt;
        } else if (newVelocity < lowest) {
            newVelocity = lowest;
            result = value + velocity * dt - (maxAccel * (dt * 0.5f)) * dt;
        }
    }
    if (outVelocity) {
        *outVelocity = newVelocity;
    }
    return result;
}

// ApproachValueWithRamp for an angle, the shorter way round; the result is in -pi..pi.
f32 ApproachAngleWithRamp(f32 angle, f32 target, f32 dt, RampProfileHead* ramp, f32* outVelocity)
{
    f32 offset = WrapAngle(target - angle);
    f32 step = ApproachValueWithRamp(0.0f, offset, dt, ramp, outVelocity);
    return WrapAngle(angle + step);
}

// ApproachValueLimitingAcceleration for an angle, the shorter way round; the result is in -pi..pi.
f32 ApproachAngleLimitingAcceleration(f32 angle, f32 velocity, f32 target, f32 dt, RampProfile* ramp, f32* outVelocity)
{
    f32 offset = WrapAngle(target - angle);
    f32 step = ApproachValueLimitingAcceleration(0.0f, velocity, offset, dt, ramp, outVelocity);
    return WrapAngle(angle + step);
}

// ApproachValueWithRamp for a point, along the line to the target.
u128 ApproachPointWithRamp(u128 point, u128 target, f32 dt, RampProfileHead* ramp, Vec4* outVelocity)
{
    f32 speed;
    Vu0::Vec pointVec;
    Vu0::Vec targetVec;
    pointVec.q = point;
    targetVec.q = target;
    Vu0::Vec offset;
    offset = Vu0::Sub(targetVec, pointVec);
    f32 distance = Vu0::ToFloat(Vu0::Length(offset));
    if (distance > 0.0001f) {
        f32 travel = ApproachValueWithRamp(0.0f, distance, dt, ramp, &speed);
        if (outVelocity) {
            Vu0::Q(*outVelocity) = Vu0::MulX(offset, Vu0::Vec::Scalar(speed / distance)).q;
        }
        return Vu0::MulAddX(pointVec, offset, Vu0::Vec::Scalar(travel / distance)).q;
    }
    if (outVelocity) {
        *outVelocity = g_zeroVector;
    }
    return target;
}

// ApproachValueWithRamp for a rotation, about the axis of the turn that is left. Writes the new rotation and
// the spin it ends with, each optional.
void ApproachRotationWithRamp(Mat3* rotation, const Mat3* target, RampProfileHead* ramp, f32 dt, Mat3* outRotation, Vec4* outSpin)
{
    Mat3 difference;
    Mat3 turn;
    Vec4 axis;
    f32 angle;
    f32 speed;
    ComputeTurnBetweenRotations(rotation, target, &difference);
    ConvertMatrixToAxisAngle(&difference, &angle, &axis);
    f32 travel = ApproachValueWithRamp(0.0f, angle, dt, ramp, &speed);
    if (outRotation) {
        if (travel == angle) {
            *outRotation = *target;
        } else {
            BuildAxisAngleMatrix(&axis, travel, &turn);
            *outRotation = MulRotation(turn, *rotation);
        }
    }
    if (outSpin) {
        Vu0::Q(*outSpin) = Vu0::MulX(Vu0::Q(axis), Vu0::LoadScalar(speed));
    }
}

// RandomIntInRange takes NextRandom's value modulo this prime first, then modulo the span.
#define RANDOM_INT_PRIME 611957

// A random integer from lo to hi, both included. The span must be under RANDOM_INT_PRIME.
s32 RandomIntInRange(s32 lo, s32 hi)
{
    if (lo == hi) {
        return lo;
    }
    s32 value = (s32)NextRandom();
    s32 span = hi - lo + 1;
    value %= RANDOM_INT_PRIME;
    value %= span;
    return lo + value;
}

// Scales NextRandom's 31 bits to 0..1.
#define RANDOM_TO_UNIT 4.656613e-10f

// A random float from lo to hi, both included.
f32 RandomFloatInRange(f32 lo, f32 hi)
{
    f32 value;
    if (lo != hi) {
        s32 bits = NextRandom();
        value = lo + (hi - lo) * (f32)bits * RANDOM_TO_UNIT;
    } else {
        value = lo;
    }
    return value;
}

// A random number with a normal distribution around mean, by the polar method of Box and Muller, no further
// than limit from it (0 for no limit).
f32 RandomGaussian(f32 mean, f32 deviation, f32 limit)
{
    f32 x;
    f32 y;
    f32 radiusSquared;
    // A random point strictly inside the unit circle (not its center).
    do {
        x = RandomFloatInRange(-1.0f, 1.0f);
        y = RandomFloatInRange(-1.0f, 1.0f);
        radiusSquared = x * x + y * y;
    } while (radiusSquared > 1.0f || radiusSquared == 0.0f);
    f32 value = mean + deviation * y * Fpu::Sqrt(Logarithm(radiusSquared) * -2.0f / radiusSquared);
    if (limit != 0.0f) {
        value = ClampBetween(value, mean - limit, mean + limit);
    }
    return value;
}

// Whether a and b are within tolerance of each other, relative to a's size when it is over 1.
s32 AreFloatsNearlyEqual(f32 a, f32 b, f32 tolerance)
{
    f32 scale = MaxF(1.0f, fabsf(a));
    return fabsf(a - b) / scale < tolerance;
}

// Solves a x^2 + b x + c = 0, a not 0: writes its real roots to roots, for a > 0 the larger first. Returns
// their number (1 for two within 0.0002, 0 for none).
s32 SolveQuadratic(f32 a, f32 b, f32 c, f32* roots)
{
    f32 discriminant = b * b - a * (4.0f * c);
    if (discriminant < 0.0f) {
        return 0;
    }
    // From here on, how far the roots are from their middle
    a *= 2.0f;
    discriminant = Fpu::Sqrt(discriminant) / a;
    b /= a;
    if (fabsf(discriminant) < 0.0001f) {
        roots[0] = -b;
        return 1;
    }
    roots[0] = -b + discriminant;
    roots[1] = -b - discriminant;
    return 2;
}

// The quadratic curve whose value at t is curve's at scale t + shift.
void RemapQuadraticParameter(const QuadraticCurve* curve, f32 scale, f32 shift, QuadraticCurve* out)
{
    out->c[2] = curve->c[2] * scale * scale;
    out->c[1] = 2.0f * curve->c[2] * scale * shift + curve->c[1] * scale;
    out->c[0] = curve->c[2] * shift * shift + curve->c[1] * shift + curve->c[0];
}

// The sine and cosine of an angle, by a polynomial fitted over a half turn.
void ComputeSinCos(f32 angle, f32* outSine, f32* outCosine)
{
    // Take off the half turns that leave the angle in -pi/2..pi/2; an odd number of them changes both
    // signs
    f32 halfTurns = (angle + HALF_PI) * INV_PI;
    s32 halfTurn = (s32)halfTurns;
    if (halfTurns < 0.0f) {
        halfTurn--;
    }
    angle -= (f32)halfTurn * PI;
    if (halfTurn & 1) {
        angle = -angle;
    }
    f32 angleSquared = angle * angle;
    f32 sine = angle;
    angle *= angleSquared;
    sine += angle * -0.16666657f;
    angle *= angleSquared;
    sine += angle * 0.00833302550f;
    angle *= angleSquared;
    sine += angle * -0.00019807414f;
    angle *= angleSquared;
    sine += angle * 2.601887e-6f;
    f32 cosine = Fpu::Sqrt(1.0f - sine * sine);
    if (halfTurn & 1) {
        *outCosine = -cosine;
    } else {
        *outCosine = cosine;
    }
    *outSine = sine;
}

// TruncateFloat for a double.
double TruncateDouble(double x)
{
    DoubleBits bits;
    bits.d = x;
    s32 exponent = ((u16)(bits.u >> DOUBLE_MANTISSA_BITS) & DOUBLE_EXPONENT_FIELD_MAX) - DOUBLE_EXPONENT_BIAS;
    if (exponent < 0) {
        return 0.0;
    }
    if (exponent < DOUBLE_MANTISSA_BITS) {
        // Bits of the 52-bit fraction below the binary point.
        u64 fraction = ((u64)1 << (DOUBLE_MANTISSA_BITS - exponent)) - 1;
        u64 mantissa = bits.u & ((u64)-1 >> 12);
        if ((mantissa & fraction) == fraction) {
            bits.u = (bits.u & ((u64)0xFFF0 << 48)) | (mantissa & ~fraction & ((u64)-1 >> 12));
            x = bits.d;
            x += 1.0;
        } else {
            bits.u = (bits.u & ((u64)0xFFF0 << 48)) | (mantissa & ~fraction & ((u64)-1 >> 12));
            x = bits.d;
        }
    }
    return x;
}

// Rounds a float toward zero, except that one a rounding error below a whole number (every bit of its
// fraction set) becomes that number.
// Bug: adds 1 to such a negative number too: -1.9999999 becomes 0.
f32 TruncateFloat(f32 x)
{
    f32 buf[2];
    u64* bitsPtr = (u64*)buf;
    buf[0] = x;
    u64 bits = *bitsPtr;
    u32 biasedExponent = (u32)((s64)(bits << 9) >> 32) & FLOAT_EXPONENT_FIELD_MAX;
    s32 exponent = (s32)biasedExponent - FLOAT_EXPONENT_BIAS;
    if (exponent < 0) {
        return 0.0f;
    }
    if (exponent < FLOAT_MANTISSA_BITS) {
        // Bits of the 23-bit fraction below the binary point.
        s32 mask = (s32)(((u64)1 << (FLOAT_MANTISSA_BITS - exponent)) - 1);
        s32 fraction = *(s32*)buf & FLOAT_MANTISSA_MASK;
        if ((fraction & mask) == mask) {
            u64 kept = (u64)(s64)(fraction & ~mask);
            *bitsPtr = (bits & (s32)~FLOAT_MANTISSA_MASK) | kept;
            buf[0] += 1.0f;
        } else {
            u64 kept = (u64)(s64)(fraction & ~mask);
            *bitsPtr = (bits & (s32)~FLOAT_MANTISSA_MASK) | kept;
        }
    }
    return buf[0];
}

// x modulo y, in 0..y for a negative x too.
f32 WrapModulo(f32 x, f32 y)
{
    f32 remainder = FloatRemainder(x, y);
    if (remainder < 0.0f) {
        remainder += y;
    }
    return remainder;
}

// The coefficients c0 + c1 t + c2 t^2 of the curve through value0 at t = 0, value1 at 1 and valueAt at at.
void FitQuadraticCurve(f32* coeffs, f32 value0, f32 value1, f32 at, f32 valueAt)
{
    f32 riseAt = valueAt - value0;
    f32 riseAtOne = value1 - value0;
    coeffs[0] = value0;
    f32 curvature = (riseAt / at - riseAtOne) / (at - 1.0f);
    coeffs[2] = curvature;
    coeffs[1] = riseAtOne - curvature;
}

// Whether x is inside the range, its ends left out.
s32 IsInsideRange(ValueRange* range, f32 x)
{
    return range->lo < x && x < range->hi;
}

// Whether x is inside any of the ranges.
s32 IsInsideAnyRange(s32 count, ValueRange* ranges, f32 x)
{
    for (s32 i = 0; i < count; i++) {
        if (IsInsideRange(&ranges[i], x)) {
            return 1;
        }
    }
    return 0;
}

// x limited to the range.
f32 ClampToRange(ValueRange* range, f32 x)
{
    if (x < range->lo) {
        return range->lo;
    }
    if (range->hi < x) {
        return range->hi;
    }
    return x;
}

// The ascending order of two floats (ElementCompareFn).
s32 CompareFloats(f32* a, f32* b)
{
    f32 left = *a;
    f32 right = *b;
    if (right < left) {
        return 1;
    }
    if (left < right) {
        return -1;
    }
    return 0;
}

// Probably a check of a vector for debug builds; it does nothing in this one.
void DebugCheckVector(Vec4* v)
{
}

// A point of the function FindLocalMinimum searches.
struct MinimumSample {
    f32 x;
    f32 y;
};

// How often FindLocalMinimum halves its bracket.
#define MINIMUM_SEARCH_STEPS 10

// Finds a minimum of fn(ctx, x) near x, between lo and hi: walks downhill by step until the function rises on
// both sides, then halves that bracket. Writes the minimum's place and value, each optional.
void FindLocalMinimum(MinimumFn fn, void* ctx, f32 x, f32 step, f32 lo, f32 hi, f32* outX, f32* outY)
{
    // The bracket's low end, the midpoint below the middle, the middle, the midpoint above it
    // and the high end.
    MinimumSample samples[5];
    x = ClampBetween(x, lo, hi);
    samples[0].x = MaxF(lo, x - step);
    samples[0].y = fn(ctx, samples[0].x);
    samples[2].x = x;
    samples[2].y = fn(ctx, samples[2].x);
    samples[4].x = MinF(hi, x + step);
    samples[4].y = fn(ctx, samples[4].x);
    for (;;) {
        if (samples[0].y < samples[2].y) {
            samples[4] = samples[2];
            samples[2] = samples[0];
            samples[0].x = MaxF(lo, 2.0f * samples[2].x - samples[4].x);
            samples[0].y = fn(ctx, samples[0].x);
        } else if (samples[4].y < samples[2].y) {
            samples[0] = samples[2];
            samples[2] = samples[4];
            samples[4].x = MinF(hi, 2.0f * samples[2].x - samples[0].x);
            samples[4].y = fn(ctx, samples[4].x);
        } else {
            break;
        }
    }
    for (s32 i = 0; i < MINIMUM_SEARCH_STEPS; i++) {
        samples[1].x = (samples[0].x + samples[2].x) * 0.5f;
        samples[1].y = fn(ctx, samples[1].x);
        samples[3].x = (samples[2].x + samples[4].x) * 0.5f;
        samples[3].y = fn(ctx, samples[3].x);
        if (samples[1].y < samples[2].y) {
            if (samples[1].y < samples[3].y) {
                samples[4] = samples[2];
                samples[2] = samples[1];
            } else {
                samples[0] = samples[2];
                samples[2] = samples[3];
            }
        } else if (samples[2].y <= samples[3].y) {
            samples[0] = samples[1];
            samples[4] = samples[3];
        } else {
            samples[0] = samples[2];
            samples[2] = samples[3];
        }
    }
    if (outX) {
        *outX = samples[2].x;
    }
    if (outY) {
        *outY = samples[2].y;
    }
}
