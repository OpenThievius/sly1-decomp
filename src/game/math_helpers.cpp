// SPDX-License-Identifier: CC0-1.0
// The file from 0x1EA408 to 0x1EB460 (its .data from 0x275C40): the scalar helpers (angles,
// approaches with ramp profiles, random numbers, quadratics, sine and cosine, truncation, ranges, a
// local minimum search) and the constant vectors and ranges other files read (g_zeroQuad,
// g_unitXQuad, g_unitRange, g_signedUnitRange). The range 0x1E88D0 to 0x1F2758 has one static
// initializer, warp_menu.cpp's at its end, and retail shows no padding or other file edge inside
// it, so it could have been one file; it is cut by role, and each cut is a choice
// (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a file"). Only InitMzRubyDodgeCollider
// (mz_ruby_boss.cpp, from 0x1EB460) of the range reads this file's data (g_unitRange), so both its
// cuts could lie anywhere from 0x1EA118 to 0x1EB460 (world_update.cpp says why); they are where the
// helpers begin and end, and the data between the two neighbors' is put with the helpers. Its name
// is ours, after its role.
#include "common.h"
#include "fpu.h"
#include "globals.h"
#include "mul_rotation.h"
#include "asm_func.h"
#include "functions/matrix.h"
#include "functions/random.h"
#include "functions/math_helpers.h"
#include "double_bits.h"
#include "math_constants.h"

extern "C" f32 FloatRemainder(f32 x, f32 y);
extern "C" f32 Logarithm(f32 x);
extern "C" double AddDoubles(double a, double b);

// size: GetAimYawCurve/GetAimPitchCurve copy it as a 16-byte vector
Quad16 g_zeroQuad = {0};
f32 g_unitXQuad[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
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

// Moves a value toward a target for dt seconds under a ramp profile: it runs at maxSpeed, and over
// the last rampTime seconds before the target its speed falls linearly to endSpeed. Gives the new
// value, and the velocity it ends with in outVelocity if given.
//
// With s the time still to go inside the ramp, the speed is endSpeed + (maxSpeed - endSpeed) s /
// rampTime and the distance still to go endSpeed s + (maxSpeed - endSpeed) s^2 / (2 rampTime); the
// ramp itself is (endSpeed + maxSpeed) rampTime / 2 long.
f32 ApproachValueWithRamp(f32 value, f32 target, f32 dt, RampProfile* ramp, f32* outVelocity)
{
    f32 roots[4];
    s32 below = 0;
    f32 distance = value - target;
    f32 rampDistance;
    f32 velocity;       // toward the target, so negative
    f32 remaining;
    f32 timeToGo;
    if (distance < 0.0f) {
        below = 1;
        distance = -distance;
    }
    // Beyond the ramp: cruise at maxSpeed, stopping short if the time runs out first.
    rampDistance = (ramp->endSpeed + ramp->maxSpeed) * ramp->rampTime * 0.5f;
    if (rampDistance <= distance) {
        f32 cruiseTime = (distance - rampDistance) / ramp->maxSpeed;
        if (dt <= cruiseTime) {
            remaining = distance - ramp->maxSpeed * dt;
            velocity = -ramp->maxSpeed;
            goto done;
        }
        dt = dt - cruiseTime;
        distance = rampDistance;
    }
    // Inside the ramp: solve for the time to go from here, step dt along it, and read the
    // distance and speed left at that point (none, at endSpeed, once it arrives).
    SolveQuadratic((ramp->maxSpeed - ramp->endSpeed) / (ramp->rampTime + ramp->rampTime), ramp->endSpeed, -distance, roots);
    timeToGo = roots[0] - dt;
    if (0.0f < timeToGo) {
        remaining = (ramp->maxSpeed - ramp->endSpeed) * timeToGo * timeToGo / (ramp->rampTime + ramp->rampTime) + ramp->endSpeed * timeToGo;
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
        remaining = remaining + target;
        if (outVelocity) {
            *outVelocity = velocity;
        }
    }
    return remaining;
}

// The same as ApproachValueWithRamp but with the rate of change of the velocity also limited by the
// profile's maxAccel (when positive): if the new velocity would differ from the old velocity by
// more than maxAccel times dt, it is clamped and the value is moved with the constant acceleration
// instead. The new velocity goes to outVelocity if given.
f32 ApproachValueClampingVelocity(f32 value, f32 velocity, f32 target, f32 dt, void* profile, f32* outVelocity)
{
    RampProfile* ramp = (RampProfile*)profile;
    f32 newVelocity;
    f32 result = ApproachValueWithRamp(value, target, dt, ramp, &newVelocity);
    f32 maxAccel = ramp->maxAccel;
    if (0.0f < maxAccel) {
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
    if (outVelocity != NULL) *outVelocity = newVelocity;
    return result;
}

LINKER_REMNANT(func_001EA720);

// ApproachValueWithRamp for an angle: steps along the wrapped difference to the target and wraps
// the result to -pi..pi.
f32 ApproachAngleWithRamp(f32 angle, f32 target, f32 dt, void* profile, f32* outVelocity)
{
    f32 offset = WrapAngle(target - angle);
    f32 step = ApproachValueWithRamp(0.0f, offset, dt, (RampProfile*)profile, outVelocity);
    return WrapAngle(angle + step);
}

// ApproachValueClampingVelocity for an angle: the step is taken along the wrapped difference to the
// target and the result is wrapped to -pi..pi.
f32 ApproachAngleClampingVelocity(f32 angle, f32 velocity, f32 target, f32 dt, void* self, f32* out)
{
    f32 offset = WrapAngle(target - angle);
    f32 step = ApproachValueClampingVelocity(0.0f, velocity, offset, dt, self, out);
    return WrapAngle(angle + step);
}

// from moved toward to over dt seconds by ApproachValueWithRamp of the distance between them under
// ramp, along the line between them; the velocity (toward to) is stored to vel when it is given.
// to itself, and a zero velocity, when the two are nearer than 1e-4.
u128 ApproachPointWithRamp(u128 from, u128 to, f32 dt, RampProfile* ramp, Vec4* vel)
{
    f32 step;
    Vu0::Vec fromVec;
    Vu0::Vec toVec;
    fromVec.q = from;
    toVec.q = to;
    Vu0::Vec delta;
    delta = Vu0::Sub(toVec, fromVec);
    f32 len = Vu0::ToFloat(Vu0::Length(delta));
    if (0.0001f < len) {
        f32 travel = ApproachValueWithRamp(0.0f, len, dt, ramp, &step);
        if (vel != NULL) {
            Vu0::Q(*vel) = Vu0::MulX(delta, Vu0::Vec::Scalar(step / len)).q;
        }
        return Vu0::MulAddX(fromVec, delta, Vu0::Vec::Scalar(travel / len)).q;
    }
    if (vel != NULL) {
        *vel = g_zeroVector;
    }
    return to;
}

// Turns the rotation from toward to under a ramp profile for dt seconds: the remaining turn
// (MultiplyTransposedByMatrix3x3, from^T to, the rotation that applied after from gives to) is taken as an
// axis and angle, ApproachValueWithRamp gives how far it turns this step, and the new rotation
// (from turned by that much about the axis, from R; or the target itself when it arrives) goes to
// outRot and the spin (the axis times the angular speed, in the parent's axes) to outSpin; either
// may be null. The floats come between the pointer parameters, where the callers evaluate them.
void ApproachRotationWithRamp(Mat3* from, Mat3* to, RampProfile* ramp, f32 dt, Mat3* outRot, Vec4* outSpin)
{
    Mat3 relative;
    Mat3 built;
    Vec4 axis;
    f32 angle;
    f32 step;
    // The rotation still to make, as an axis and an angle about it.
    MultiplyTransposedByMatrix3x3(from, to, &relative);
    MatrixToAxisAngle(&relative, &angle, &axis);
    f32 travel = ApproachValueWithRamp(0.0f, angle, dt, ramp, &step);
    if (outRot != NULL) {
        if (travel == angle) {
            *outRot = *to;
        } else {
            BuildAxisAngleMatrix(&axis, travel, &built);
            MulRotationRowsX(outRot, built, *from);
        }
    }
    if (outSpin != NULL) {
        Vu0::Q(*outSpin) = Vu0::MulX(Vu0::Q(axis), Vu0::ScalarAt(step));
    }
}

// A random integer from lo to hi inclusive (lo when they are equal): NextRandom reduced modulo
// 611957 and then modulo the span, so a span over 611957 never reaches its top values, and the
// low values of any span not dividing 611957 come slightly more often.
s32 RandomIntInRange(s32 lo, s32 hi)
{
    if (lo == hi) {
        return lo;
    }
    s32 value = (s32)(u32)NextRandom();
    s32 span = hi - lo + 1;
    value = value % 0x95675; // first reduced modulo 611957
    value = value % span;
    return lo + value;
}

// NextRandom's 31-bit value scaled to 0..1 (1 / 2^31).
#define RANDOM_TO_UNIT 4.656613e-10f

// A random float between lo and hi (lo when they are equal): lo + (hi - lo) times NextRandom over
// 2^31. The float conversion of the 31-bit value can round up to 2^31, so hi itself can come out.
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

// A random number with a normal distribution around mean with the given deviation (the polar method
// of Box and Muller: a random point (x, y) in the unit circle, r^2 = x^2 + y^2, gives the Gaussian
// y sqrt(-2 ln(r^2) / r^2)), clamped to mean plus or minus limit when limit is not 0.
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
        f32 lo = mean - limit;
        f32 hi = mean + limit;
        if (value < lo) {
            value = lo;
        } else if (hi < value) {
            value = hi;
        }
    }
    return value;
}

// True when |a - b| is below tolerance relative to the larger of 1 and |a|.
s32 AreFloatsNearlyEqual(f32 a, f32 b, f32 tolerance)
{
    f32 scale = 1.0f;
    scale = scale >? __builtin_fabsf(a);
    return __builtin_fabsf(a - b) / scale < tolerance;
}

// Real roots of a x^2 + b x + c written to roots: returns 0 for a negative discriminant, else the
// roots -b / 2a +- sqrt(discriminant) / 2a, the + one first (the larger for a > 0); 1 root (-b / 2a)
// when sqrt(discriminant) / 2a is under 0.0001 in magnitude, 2 otherwise. a must not be 0.
s32 SolveQuadratic(f32 a, f32 b, f32 c, f32* roots)
{
    f32 discriminant = b * b - a * (4.0f * c);
    if (discriminant < 0.0f) {
        return 0;
    }
    // roots = -b/2a +- sqrt(discriminant)/2a; discriminant goes on to hold the second term.
    a = a + a;
    discriminant = Fpu::Sqrt(discriminant) / a;
    b = b / a;
    if (__builtin_fabsf(discriminant) < 0.0001f) {
        roots[0] = -b;
        return 1;
    }
    roots[0] = -b + discriminant;
    roots[1] = -b - discriminant;
    return 2;
}

// Rewrites quadratic coefficients (x, y, z) for the parameter change t -> scale t + shift, giving
// the coefficients of the same curve in the new parameter.
void RemapQuadraticParameter(Vec3* in, f32 scale, f32 shift, Vec3* out)
{
    out->z = in->z * scale * scale;
    out->y = (in->z + in->z) * scale * shift + in->y * scale;
    out->x = (in->z * shift * shift + in->y * shift) + in->x;
}

// Computes sine and cosine of an angle in radians: the angle is reduced to a half turn around zero
// (flipping its sign for odd half turns), the sine comes from a degree-9 polynomial and the cosine
// from the square root of 1 - sine squared, with the sign of the half turn.
// The floats come between the pointer parameters, where the callers evaluate them.
void ComputeSinCos(f32 angle, f32* sinOut, f32* cosOut)
{
    // Whole half turns from -pi/2: the angle moved into -pi/2..pi/2.
    f32 halfTurns = (angle + HALF_PI) * INV_PI;
    s32 halfTurn = (s32)halfTurns;
    if (halfTurns < 0.0f) {
        halfTurn--;
    }
    angle -= (f32)halfTurn * PI;
    if (halfTurn & 1) {
        angle = -angle;
    }
    // sin(x) = x - x^3/6 + x^5/120 - x^7/5040 + x^9/362880, with fitted coefficients.
    f32 angleSquared = angle * angle;
    f32 sine = angle;
    angle *= angleSquared;
    sine += angle * -0.166666567f;
    angle *= angleSquared;
    sine += angle * 0.00833302550f;
    angle *= angleSquared;
    sine += angle * -0.000198074136f;
    angle *= angleSquared;
    sine += angle * 2.60188699e-06f;
    f32 cosine = Fpu::Sqrt(1.0f - sine * sine);
    if (halfTurn & 1) {
        *cosOut = -cosine;
    } else {
        *cosOut = cosine;
    }
    *sinOut = sine;
}

// The double version of TruncateFloat: clears the fraction bits below the binary point, and adds
// 1.0 to the result when they were all ones.
double TruncateDouble(double x)
{
    DoubleBits bits;
    bits.d = x;
    s32 exponent = ((u16)(bits.u >> 52) & 0x7FF) - 0x3FF;
    if (exponent < 0) {
        return 0.0;
    }
    if (exponent < 52) {
        // Bits of the 52-bit fraction below the binary point.
        u64 fraction = ((u64)1 << (52 - exponent)) - 1;
        u64 mantissa = bits.u & ((u64)-1 >> 12);
        if ((mantissa & fraction) == fraction) {
            bits.u = (bits.u & ((u64)0xFFF0 << 48)) | (mantissa & ~fraction & ((u64)-1 >> 12));
            x = bits.d;
            x = AddDoubles(x, 1.0);
        } else {
            bits.u = (bits.u & ((u64)0xFFF0 << 48)) | (mantissa & ~fraction & ((u64)-1 >> 12));
            x = bits.d;
        }
    }
    return x;
}

// Rounds a float toward zero by clearing the fraction bits below the binary point (0 for |x| < 1);
// when the cleared bits were all ones it adds 1.0 to the result, whatever x's sign: 1.99999988
// gives 2.0, and -1.99999988 gives 0.0.
f32 TruncateFloat(f32 x)
{
    f32 buf[2];
    u64* bitsPtr = (u64*)buf;
    buf[0] = x;
    u64 bits = *bitsPtr;
    u32 biasedExponent = (u32)((s64)(bits << 9) >> 32) & 0xFF;
    s32 exponent = (s32)biasedExponent - 0x7F;
    if (exponent < 0)
        return 0.0f;
    if (exponent < 23) {
        // Bits of the 23-bit fraction below the binary point.
        s32 mask = (s32)(((u64)1 << (23 - exponent)) - 1);
        s32 fraction = *(s32*)buf & 0x7FFFFF;
        if ((fraction & mask) == mask) {
            u64 kept = (u64)(s64)(fraction & ~mask);
            *bitsPtr = (bits & (s32)0xFF800000) | kept;
            buf[0] = buf[0] + 1.0f;
        } else {
            u64 kept = (u64)(s64)(fraction & ~mask);
            *bitsPtr = (bits & (s32)0xFF800000) | kept;
        }
    }
    return buf[0];
}

// x modulo y with the result always in 0..y (a negative remainder gets y added).
f32 WrapModulo(f32 x, f32 y)
{
    f32 remainder = FloatRemainder(x, y);
    if (remainder < 0.0f) {
        remainder += y;
    }
    return remainder;
}

// Fits c0 + c1 t + c2 t^2 through value0 at t = 0, value1 at t = 1 and valueAt at t = at and stores
// the three coefficients.
void FitQuadraticCurve(f32* coeffs, f32 value0, f32 value1, f32 at, f32 valueAt)
{
    f32 riseAt = valueAt - value0;
    f32 riseAtOne = value1 - value0;
    coeffs[0] = value0;
    f32 curvature = riseAt / at - riseAtOne;
    curvature = curvature / (at - 1.0f);
    coeffs[2] = curvature;
    coeffs[1] = riseAtOne - curvature;
}

// True when x is strictly between the range's lo and hi.
s32 IsInsideRange(ValueRange* span, f32 x)
{
    return span->lo < x && x < span->hi;
}

// True when x lies inside any of the count ranges in spans.
s32 IsInsideAnyRange(s32 count, ValueRange* spans, f32 x)
{
    for (s32 i = 0; i < count; i++) {
        if (IsInsideRange(&spans[i], x)) {
            return 1;
        }
    }
    return 0;
}

// x limited to the range's lo..hi.
f32 ClampToRange(ValueRange* span, f32 x)
{
    if (x < span->lo) {
        return span->lo;
    }
    if (span->hi < x) {
        return span->hi;
    }
    return x;
}

// qsort-style comparison of the floats two pointers refer to: 1, -1 or 0.
s32 CompareFloats(f32* a, f32* b)
{
    f32 left = *a;
    f32 right = *b;
    if (right < left) return 1;
    if (left < right) return -1;
    return 0;
}

// Does nothing; its one caller passes it the address of a 16-byte local of its frame.
void IgnoreStackLocal(Vec4* local)
{
}

// A sample FindLocalMinimum keeps: an argument and the function's value there.
struct MinimumSample {
    f32 x;
    f32 y;
};

typedef f32 (*MinimumFn)(void* ctx, f32 x);

// Finds a local minimum of fn(ctx, x) near x (outputs the position and the value in outX and outY):
// with three samples x - step, x, x + step (clamped to lo..hi) it steps the three a spacing at a
// time toward the lower end until the middle one is lowest, then halves the bracket ten times
// (five samples: the two ends, the middle and the midpoints on either side of it).
void FindLocalMinimum(MinimumFn fn, void* ctx, f32 x, f32 step, f32 lo, f32 hi, f32* outX, f32* outY)
{
    // The bracket's low end, the midpoint below the middle, the middle, the midpoint above it
    // and the high end.
    MinimumSample samples[5];
    x = x < lo ? lo : (hi < x ? hi : x);
    samples[0].x = lo >? x - step;
    samples[0].y = fn(ctx, samples[0].x);
    samples[2].x = x;
    samples[2].y = fn(ctx, samples[2].x);
    samples[4].x = hi <? x + step;
    samples[4].y = fn(ctx, samples[4].x);
    for (;;) {
        if (samples[0].y < samples[2].y) {
            samples[4] = samples[2];
            samples[2] = samples[0];
            samples[0].x = lo >? samples[2].x + samples[2].x - samples[4].x;
            samples[0].y = fn(ctx, samples[0].x);
        } else if (samples[4].y < samples[2].y) {
            samples[0] = samples[2];
            samples[2] = samples[4];
            samples[4].x = hi <? samples[2].x + samples[2].x - samples[0].x;
            samples[4].y = fn(ctx, samples[4].x);
        } else {
            break;
        }
    }
    for (s32 i = 9; i >= 0; i--) {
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
    if (outX != NULL) {
        *outX = samples[2].x;
    }
    if (outY != NULL) {
        *outY = samples[2].y;
    }
}

LINKER_REMNANT(func_001EB458);
