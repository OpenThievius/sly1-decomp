// SPDX-License-Identifier: CC0-1.0
// Vectors: polar directions, perpendiculars, the angle between two, the closest points of two lines and
// segments, launch velocities. Angles are in radians, headings from x toward y about z.
#include "common.h"
#include "vu0.h"
#include "fpu.h"
#include "collider.h"
#include "world.h"
#include "normalize.h"
#include "functions/math_helpers.h"
#include "functions/arccosine.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/cosine.h"
#include "functions/global_tables.h"
#include "functions/sine.h"
#include "functions/tangent.h"
#include "functions/world.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "libm.h"

// The point at height z at a distance in the direction of a heading.
void ComputePolarOffset(Vec4* out, f32 heading, f32 distance, f32 z)
{
    f32 sine;
    f32 cosine;
    ComputeSinCos(heading, &sine, &cosine);
    out->x = cosine * distance;
    out->y = sine * distance;
    out->z = z;
}

// The vector of a length with a heading and an elevation above the xy plane (ConvertVectorToAngles goes back).
void ComputeDirectionFromAngles(Vec4* out, f32 heading, f32 elevation, f32 length)
{
    f32 sinHeading, cosHeading;
    f32 sinElevation, cosElevation;
    ComputeSinCos(heading, &sinHeading, &cosHeading);
    ComputeSinCos(elevation, &sinElevation, &cosElevation);
    out->x = cosElevation * cosHeading * length;
    out->y = cosElevation * sinHeading * length;
    out->z = sinElevation * length;
}

// Splits v into its parts along and across a unit axis, each optional. Returns the length along it, negative
// against it.
f32 SplitVectorAlongAxis(const Vec4* v, const Vec4* axis, Vec4* along, Vec4* across)
{
    u128 direction = Vu0::Q(*axis);
    u128 vector = Vu0::Q(*v);
    u128 length = Vu0::Dot(vector, direction);
    Vu0::Vec part;
    part = Vu0::MulX(Vu0::Vec::Of(direction), Vu0::Vec::Of(length));
    if (along) {
        Vu0::Q(*along) = part.q;
    }
    if (across) {
        Vu0::Q(*across) = Vu0::Sub(vector, part.q);
    }
    return Vu0::ToFpuFloat(length);
}

// Builds two unit vectors perpendicular to dir and to each other: out[0] is hint cross dir (or fallback
// cross dir when hint is nearly parallel to dir), out[1] dir cross that, the one nearer the hint.
void BuildPerpendicularPair(Vec4* dir, Vec4* out, const Vec4* hint, const Vec4* fallback)
{
    u128 direction = Vu0::Q(*dir);
    u128 side = Vu0::Cross(Vu0::Q(*hint), direction);
    if (Vu0::ToFloat(Vu0::Dot(side, side)) < 0.0001f) {
        side = Vu0::Cross(Vu0::Q(*fallback), direction);
    }
    u128 up = Vu0::Cross(direction, side);
    Vu0::Q(out[0]) = Vu0::Normalize(side);
    Vu0::Q(out[1]) = Vu0::Normalize(up);
}

// A unit vector perpendicular to v, whichever way it points.
void ComputeUnitPerpendicular(const Vec4* v, Vec4* out)
{
    Vec4 w;
    f32 x = v->x;
    f32 ax = fabsf(x);
    f32 y = v->y;
    f32 ay = fabsf(y);
    f32 z = v->z;
    f32 az = fabsf(z);
    // w is perpendicular to v too, made of v's two larger components so that it is never near zero
    if (ax <= ay) {
        if (ax <= az) {
            w.x = 0.0f;
            w.y = z;
            w.z = -y;
        } else {
            w.x = y;
            w.y = -x;
            w.z = 0.0f;
        }
    } else if (ay <= az) {
        w.x = z;
        w.y = 0.0f;
        w.z = -x;
    } else {
        w.x = y;
        w.y = -x;
        w.z = 0.0f;
    }
    Vu0::Q(*out) = Vu0::Normalize(Vu0::Cross(Vu0::Q(*v), Vu0::Q(w)));
}

// The angle between a and b, 0 to pi, and the unit axis (optional) about which a positive turn by it takes
// a to b. The angle is 0, about x, when either has no length.
// Bug: writes to a null axis in that case.
f32 ComputeAngleBetweenVectors(const Vec4* a, const Vec4* b, Vec4* axis)
{
    f32 lengthA = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(*a)));
    f32 lengthB = Vu0::ToFloat(Vu0::Length(Vu0::Q(*b)));
    if (lengthA < 0.0001f || lengthB < 0.0001f) {
        *axis = g_unitXVector;
        return 0.0f;
    }
    if (axis) {
        Vu0::Q(*axis) = Vu0::Cross(Vu0::Q(*a), Vu0::Q(*b));
        f32 length = Vu0::ToFloat(Vu0::Length(Vu0::Q(*axis)));
        if (length > 1e-8f) {
            Vu0::Q(*axis) = Vu0::MulX(Vu0::Q(*axis), Vu0::Scalar(1.0f / length));
        } else {
            ComputeUnitPerpendicular(a, axis);
        }
    }
    return Arccosine(Vu0::ToFloat(Vu0::Dot(Vu0::Q(*a), Vu0::Q(*b))) / (lengthA * lengthB));
}

// Finds where the lines a-b and c-d come closest: outParams[0] along a-b and outParams[1] along c-d, 0 at
// the first point and 1 at the second. normal gets the unit direction from the first line to the second
// there, and dist the distance. Parallel lines are measured from a to c.
//
// With n = (b - a) x (d - c), the params are ((c - a) x (d - c)) . n / |n|^2 and
// ((c - a) x (b - a)) . n / |n|^2.
void FindClosestLineParams(const Vec4* a, const Vec4* b, const Vec4* c, const Vec4* d, f32* outParams, f32* dist, Vec4* normal)
{
    u128 ab = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    u128 cd = Vu0::Sub(Vu0::Q(*d), Vu0::Q(*c));
    u128 ac = Vu0::Sub(Vu0::Q(*c), Vu0::Q(*a));
    Vu0::Vec n;
    n.q = Vu0::Cross(ab, cd);
    f32 normalSq = Vu0::ToFloat(Vu0::Dot(n.q, n.q));
    if (normalSq < 0.0001f) {
        outParams[0] = outParams[1] = 0.0f;
        n.q = ac;
    } else {
        outParams[0] = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Cross(ac, cd), n.q)) / normalSq;
        outParams[1] = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Cross(ac, ab), n.q)) / normalSq;
        if (Vu0::ToFloat(Vu0::Dot(ac, n.q)) < 0.0f) {
            n.q = Vu0::Negate(n.q);
        }
    }
    n.q = Vu0::NormalizeOr(n.q, Vu0::Q(g_unitZVector));
    Vu0::StoreX(*dist, Vu0::Dot(n.q, ac));
    Vu0::Q(*normal) = n.q;
}

// Makes v unit length in place, or fallback, and stores the length it had.
static inline void NormalizeWithLength(Vec4& v, const Vec4& fallback, f32* length)
{
    Vu0::Vec len = Vu0::Length(Vu0::Vec::Of(v));
    if (Vu0::ToFpuFloat(len) < 0.0001f) {
        v = fallback;
    } else {
        Vu0::V(v) = Vu0::DivX(Vu0::Vec::Of(v), len);
    }
    Vu0::StoreX(*length, len.q);
}

// Finds where the segments p0-p1 and q0-q1 come closest, as FindClosestLineParams does for the lines; dir
// is x when they meet. Each param is cut to its segment on its own, so the points may not be the closest when one
// of the lines' lies beyond its segment.
void FindClosestPointsOnSegments(const Vec4* p0, const Vec4* p1, const Vec4* q0, const Vec4* q1, f32* outParams,
                                 f32* dist, Vec4* dir)
{
    FindClosestLineParams(p0, p1, q0, q1, outParams, dist, dir);
    outParams[0] = ClampBetween(outParams[0], 0.0f, 1.0f);
    outParams[1] = ClampBetween(outParams[1], 0.0f, 1.0f);
    // The second point less the first
    Vu0::Vec weightP0 = Vu0::Vec::Scalar(outParams[0] - 1.0f);
    Vu0::Vec pointP0 = Vu0::Vec::Of(*p0);
    Vu0::Vec weightP1 = Vu0::Vec::Scalar(-outParams[0]);
    Vu0::Vec pointP1 = Vu0::Vec::Of(*p1);
    Vu0::Vec weightQ0 = Vu0::Vec::Scalar(1.0f - outParams[1]);
    Vu0::Vec pointQ0 = Vu0::Vec::Of(*q0);
    Vu0::Vec weightQ1 = Vu0::Vec::Scalar(outParams[1]);
    Vu0::Vec pointQ1 = Vu0::Vec::Of(*q1);
    Vu0::Q(*dir) = Vu0::MulXSum4(pointP0, weightP0, pointP1, weightP1, pointQ0, weightQ0, pointQ1, weightQ1).q;
    NormalizeWithLength(*dir, g_unitXVector, dist);
}

// The heading of a vector and its elevation above the xy plane, each optional.
void ConvertVectorToWrappedAngles(Vec4* v, f32* heading, f32* elevation)
{
    if (heading) {
        *heading = WrapAngle(ArctangentOfRatio(v->y, v->x));
    }
    if (elevation) {
        *elevation = WrapAngle(ArctangentOfRatio(v->z, Fpu::Sqrt(v->x * v->x + v->y * v->y)));
    }
}

// The spin of a rotation given by Euler angles (BuildEulerRotationMatrix) that change at rates: rates.x
// about the x axis as the turns about y and z carry it, rates.y about the y axis as the one about z
// does, and rates.z about z.
void ConvertEulerRatesToSpin(const Vec4* angles, const Vec4* rates, Vec4* out)
{
    f32 sinY, cosY;
    f32 sinZ, cosZ;
    ComputeSinCos(angles->y, &sinY, &cosY);
    ComputeSinCos(angles->z, &sinZ, &cosZ);
    out->x = cosY * cosZ * rates->x - sinZ * rates->y;
    out->y = cosY * sinZ * rates->x + cosZ * rates->y;
    out->z = -sinY * rates->x + rates->z;
}

// The gravity a body falls under; the world's when there is no body.
static inline Vec4* GetGravityFor(Collider* body)
{
    return body ? &body->gravity : &g_currentWorld->gravity;
}

// The velocity that throws an object from `from` to `to` at a pitch, under the gravity of body (the world's
// when null). A pitch of 0 is straight at the target, or level at one below, and a quarter turn straight
// up. Returns 0 when no speed gets there.
s32 ComputeLaunchVelocityForPitch(f32 pitch, Vec4* from, Vec4* to, Vec4* out, Collider* body)
{
    Vec4 toTarget;
    f32 steepness = Sine(pitch);
    Vec4* gravity = GetGravityFor(body);
    Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(*to), Vu0::Q(*from));
    f32 rise = toTarget.z;
    toTarget.z = 0.0f;
    f32 distance = Vu0::ToFloat(Vu0::Length(Vu0::Q(toTarget)));
    f32 lowest = ArctangentOfRatio(rise, distance);
    if (lowest < 0.0f) {
        lowest = 0.0f;
    }
    f32 elevation = lowest + (HALF_PI - lowest) * steepness;
    // In the time t to the target gravity brings the object down by what the straight line would pass
    // it by: g t^2 / 2 = rise - distance tan(elevation). speed is 1 / t^2 first, then the speed of the throw.
    f32 drop = rise - distance * Tangent(elevation);
    f32 speed = gravity->z / (2.0f * drop);
    if (speed <= 0.0f) {
        return 0;
    }
    f32 flatSpeed = distance * Fpu::Sqrt(speed);
    speed = flatSpeed / Cosine(elevation);
    *out = toTarget;
    out->z = distance * Tangent(elevation);
    Vu0::Q(*out) = Vu0::MulX(Vu0::Normalize(Vu0::Q(*out)), Vu0::Scalar(speed));
    return 1;
}

// The velocity that throws an object from `from` to `to` at a speed, under the gravity of body (the world's
// when null), in the flatter of the two arcs; a target below is aimed at as if level. Returns 0 when the
// speed does not get there.
//
// The flight time t solves (g^2 / 4) t^4 - (g rise + speed^2) t^2 + distance^2 + rise^2 = 0.
s32 ComputeLaunchVelocityForSpeed(f32 speed, Vec4* from, Vec4* to, Vec4* out, Collider* body)
{
    Vec4 toTarget;
    f32 accel = GetGravityFor(body)->z;
    Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(*to), Vu0::Q(*from));
    if (fabsf(accel) < 1.0f) {
        // No gravity to speak of: straight at it
        u128 speedVec = Vu0::Scalar(speed);
        Vu0::Q(*out) = Vu0::MulX(Vu0::NormalizeOr(Vu0::Q(toTarget), Vu0::Q(g_zeroVector)), speedVec);
        return 1;
    }
    f32 rise = MaxF(toTarget.z, 0.0f);
    toTarget.z = 0.0f;
    f32 distance = NormalizeVector(toTarget);
    f32 quadB = -(accel * rise + speed * speed);
    f32 quadA = accel * (accel * 0.25f);
    f32 discriminant = quadB * quadB - quadA * (4.0f * (distance * distance + rise * rise));
    if (discriminant < 0.0f) {
        return 0;
    }
    discriminant = Fpu::Sqrt(discriminant);
    f32 highTimeSq = (-quadB + discriminant) / (2.0f * quadA);
    f32 flatTimeSq = (-quadB - discriminant) / (2.0f * quadA);
    f32 time; // its square until the root is taken below
    if (flatTimeSq > 0.0f) {
        time = flatTimeSq;
    } else if (highTimeSq > 0.0f) {
        time = highTimeSq;
    } else {
        return 0;
    }
    time = Fpu::Sqrt(time);
    Vu0::Q(toTarget) = Vu0::MulX(Vu0::Q(toTarget), Vu0::Scalar(distance / time));
    out->x = toTarget.x;
    out->y = toTarget.y;
    out->z = (rise - accel * (time * 0.5f) * time) / time;
    return 1;
}

// ComputeLaunchVelocityForPitch for an object pool. When no speed gets there out stays as it was.
void ComputePoolLaunchVelocity(f32 pitch, Vec4* from, Vec4* to, Vec4* out, Collider* body)
{
    ComputeLaunchVelocityForPitch(pitch, from, to, out, body);
}

// Writes v to out, cut to length max when it is longer.
void ClampVectorLength(Vec4* v, Vec4* out, f32 max)
{
    f32 length = Vu0::ToFloat(Vu0::Length(Vu0::Q(*v)));
    if (max < length) {
        Vu0::Q(*out) = Vu0::MulX(Vu0::Q(*v), Vu0::Scalar(max / length));
    } else if (v != out) {
        *out = *v;
    }
}
