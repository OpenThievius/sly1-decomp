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
    if (limit < value) {
        value = limit;
    } else if (value < -limit) {
        value = -limit;
    }
    return value;
}

// Moves a value toward a target for dt seconds: at maxSpeed, slowing evenly to endSpeed over the last
// rampTime seconds. Returns the new value, and stores the velocity it ends with in outVelocity (optional).
//
// With s seconds to go inside the ramp, the speed is endSpeed + (maxSpeed - endSpeed) s / rampTime and the
// distance to go endSpeed s + (maxSpeed - endSpeed) s^2 / (2 rampTime).
f32 ApproachValueWithRamp(f32 value, f32 target, f32 dt, RampProfileHead* ramp, f32* outVelocity)
{
    f32 roots[2];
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
            result = value + velocity * dt + maxAccel * (dt * 0.5f) * dt;
        } else if (newVelocity < lowest) {
            newVelocity = lowest;
            result = value + velocity * dt - maxAccel * (dt * 0.5f) * dt;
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
    Vu0::Vec pointVec = Vu0::Vec::Of(point);
    Vu0::Vec targetVec = Vu0::Vec::Of(target);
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
    s32 value = (s32)NextRandom() % RANDOM_INT_PRIME;
    return lo + value % (hi - lo + 1);
}

// Scales NextRandom's 31 bits to 0..1.
#define RANDOM_TO_UNIT 4.656613e-10f

// A random float from lo to hi, both included.
f32 RandomFloatInRange(f32 lo, f32 hi)
{
    if (lo == hi) {
        return lo;
    }
    return lo + (hi - lo) * (f32)(s32)NextRandom() * RANDOM_TO_UNIT;
}

// A random number with a normal distribution around mean, by the polar method of Box and Muller, no further
// than limit from it (0 for no limit).
f32 RandomGaussian(f32 mean, f32 deviation, f32 limit)
{
    f32 x;
    f32 y;
    f32 radiusSquared;
    // A random point in the unit circle, but not its center.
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
    // From here on, discriminant is how far the roots are from their middle and b is minus the middle.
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
    // From here on, angle holds the angle's odd powers in turn: its cube, its fifth power and so on.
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
        cosine = -cosine;
    }
    *outCosine = cosine;
    *outSine = sine;
}

#define DOUBLE_MANTISSA_MASK (((u64)1 << DOUBLE_MANTISSA_BITS) - 1)

// Sets the mantissa of a double given by its bits.
static inline void SetDoubleMantissa(u64* bits, u64 mantissa)
{
    *bits = (*bits & ~DOUBLE_MANTISSA_MASK) | (mantissa & DOUBLE_MANTISSA_MASK);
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
        u64 mantissa = bits.u & DOUBLE_MANTISSA_MASK;
        if ((mantissa & fraction) == fraction) {
            SetDoubleMantissa(&bits.u, mantissa & ~fraction);
            x = bits.d;
            x += 1.0;
        } else {
            SetDoubleMantissa(&bits.u, mantissa & ~fraction);
            x = bits.d;
        }
    }
    return x;
}

// Sets the mantissa of a float given by its bits, in the low word. mantissa must fit its field.
static inline void SetFloatMantissa(u64* bits, u64 mantissa)
{
    *bits = (*bits & ~FLOAT_MANTISSA_MASK) | mantissa;
}

// Rounds a float toward zero, except that one a rounding error below a whole number (every bit of its
// fraction set) becomes that number.
// Bug: adds 1 to such a negative number too: -1.9999999 becomes 0.
f32 TruncateFloat(f32 x)
{
    // The float, in the low word of a doubleword.
    f32 value[2];
    u64* bits = (u64*)value;
    value[0] = x;
    s32 exponent = ((s32)(*bits >> FLOAT_MANTISSA_BITS) & FLOAT_EXPONENT_FIELD_MAX) - FLOAT_EXPONENT_BIAS;
    if (exponent < 0) {
        return 0.0f;
    }
    if (exponent < FLOAT_MANTISSA_BITS) {
        // Bits of the 23-bit fraction below the binary point.
        s32 fraction = ((u64)1 << (FLOAT_MANTISSA_BITS - exponent)) - 1;
        s32 mantissa = (s32)*bits & FLOAT_MANTISSA_MASK;
        if ((mantissa & fraction) == fraction) {
            SetFloatMantissa(bits, mantissa & ~fraction);
            value[0] += 1.0f;
        } else {
            SetFloatMantissa(bits, mantissa & ~fraction);
        }
    }
    return value[0];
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

// Does nothing.
void IgnoreVector(Vec4* v)
{
}

// A point of the function FindLocalMinimum searches.
struct MinimumSample {
    f32 x;
    f32 y;
};

// The bracket around the minimum: its ends, its middle, and the points halfway between.
struct MinimumBracket {
    MinimumSample low;
    MinimumSample lowMid;
    MinimumSample middle;
    MinimumSample highMid;
    MinimumSample high;
};

// How often FindLocalMinimum halves its bracket.
#define MINIMUM_SEARCH_STEPS 10

// Finds a minimum of fn(ctx, x) near x, between lo and hi: walks downhill by step until the function rises on
// both sides, then halves that bracket. Writes the minimum's place and value, each optional.
void FindLocalMinimum(MinimumFn fn, void* ctx, f32 x, f32 step, f32 lo, f32 hi, f32* outX, f32* outY)
{
    MinimumBracket bracket;
    x = ClampBetween(x, lo, hi);
    bracket.low.x = MaxF(lo, x - step);
    bracket.low.y = fn(ctx, bracket.low.x);
    bracket.middle.x = x;
    bracket.middle.y = fn(ctx, bracket.middle.x);
    bracket.high.x = MinF(hi, x + step);
    bracket.high.y = fn(ctx, bracket.high.x);
    for (;;) {
        if (bracket.low.y < bracket.middle.y) {
            bracket.high = bracket.middle;
            bracket.middle = bracket.low;
            bracket.low.x = MaxF(lo, 2.0f * bracket.middle.x - bracket.high.x);
            bracket.low.y = fn(ctx, bracket.low.x);
        } else if (bracket.high.y < bracket.middle.y) {
            bracket.low = bracket.middle;
            bracket.middle = bracket.high;
            bracket.high.x = MinF(hi, 2.0f * bracket.middle.x - bracket.low.x);
            bracket.high.y = fn(ctx, bracket.high.x);
        } else {
            break;
        }
    }
    for (s32 i = 0; i < MINIMUM_SEARCH_STEPS; i++) {
        bracket.lowMid.x = (bracket.low.x + bracket.middle.x) * 0.5f;
        bracket.lowMid.y = fn(ctx, bracket.lowMid.x);
        bracket.highMid.x = (bracket.middle.x + bracket.high.x) * 0.5f;
        bracket.highMid.y = fn(ctx, bracket.highMid.x);
        if (bracket.lowMid.y < bracket.middle.y) {
            if (bracket.lowMid.y < bracket.highMid.y) {
                bracket.high = bracket.middle;
                bracket.middle = bracket.lowMid;
            } else {
                bracket.low = bracket.middle;
                bracket.middle = bracket.highMid;
            }
        } else if (bracket.middle.y <= bracket.highMid.y) {
            bracket.low = bracket.lowMid;
            bracket.high = bracket.highMid;
        } else {
            bracket.low = bracket.middle;
            bracket.middle = bracket.highMid;
        }
    }
    if (outX) {
        *outX = bracket.middle.x;
    }
    if (outY) {
        *outY = bracket.middle.y;
    }
}
