// SPDX-License-Identifier: CC0-1.0
// Vectors: polar directions, perpendiculars, the angle between two, the closest points of two lines and
// segments, launch velocities. Angles are in radians, headings from x toward y about z.
#include "common.h"
#include "vu0.h"
#include "fpu.h"
#include "collider.h"
#include "world.h"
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

// The sine and cosine of an angle (ComputeSinCos).
struct SinCos {
    f32 sine;
    f32 cosine;
};

// The point at height z at a distance in the direction of a heading.
void ComputePolarOffset(Vec4* out, f32 heading, f32 distance, f32 z)
{
    SinCos turn;
    ComputeSinCos(heading, &turn.sine, &turn.cosine);
    out->x = turn.cosine * distance;
    out->y = turn.sine * distance;
    out->z = z;
}

// The vector of a length with a heading and an elevation above the xy plane (ConvertVectorToAngles goes back).
void ComputeDirectionFromAngles(Vec3* out, f32 heading, f32 elevation, f32 length)
{
    struct {
        SinCos heading;
        SinCos elevation;
    } turns;
    ComputeSinCos(heading, &turns.heading.sine, &turns.heading.cosine);
    ComputeSinCos(elevation, &turns.elevation.sine, &turns.elevation.cosine);
    out->x = turns.elevation.cosine * turns.heading.cosine * length;
    out->y = turns.elevation.cosine * turns.heading.sine * length;
    out->z = turns.elevation.sine * length;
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
    Vu0::Q(out[0]) = Vu0::DivX(side, Vu0::Length(side));
    Vu0::Q(out[1]) = Vu0::DivX(up, Vu0::Length(up));
}

// A unit vector perpendicular to v, whichever way it points.
void ComputeUnitPerpendicular(const Vec4* v, Vec4* out)
{
    Vec4 w;
    f32 x = v->x;
    f32 y = v->y;
    f32 ax = fabsf(x);
    f32 z = v->z;
    f32 ay = fabsf(y);
    f32 az = fabsf(z);
    // w is perpendicular to v too, made of v's two larger components so that it is never near zero
    if (ax <= ay) {
        if (ax <= az) {
            w.y = z;
            w.x = 0.0f;
            w.z = -y;
        } else {
            w.x = y;
            w.z = 0.0f;
            w.y = -x;
        }
    } else if (ay <= az) {
        w.x = z;
        w.y = 0.0f;
        w.z = -x;
    } else {
        w.x = y;
        w.z = 0.0f;
        w.y = -x;
    }
    u128 cross = Vu0::Cross(Vu0::Q(*v), Vu0::Q(w));
    Vu0::Q(*out) = Vu0::DivX(cross, Vu0::Length(cross));
}

// The angle between a and b, 0 to pi, and the unit axis (optional) about which a positive turn by it takes
// a to b. The angle is 0, about x, when either has no length.
// Bug: writes to a null axis in that case.
f32 ComputeAngleBetweenVectors(const Vec4* a, const Vec4* b, Vec4* axis)
{
    u128 lengthVecA = Vu0::Length(Vu0::Q(*a));
    u128 lengthVecB = Vu0::Length(Vu0::Q(*b));
    f32 lengthA = Vu0::ToFpuFloat(lengthVecA);
    f32 lengthB = Vu0::ToFloat(lengthVecB);
    if (lengthA < 0.0001f || lengthB < 0.0001f) {
        *axis = g_unitXVector;
        return 0.0f;
    }
    if (axis) {
        u128 cross = Vu0::Cross(Vu0::Q(*a), Vu0::Q(*b));
        Vu0::Q(*axis) = cross;
        f32 length = Vu0::ToFloat(Vu0::Length(cross));
        if (length > 1e-8f) {
            Vu0::Q(*axis) = Vu0::MulX(cross, Vu0::Scalar(1.0f / length));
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
        u128 crossCd = Vu0::Cross(ac, cd);
        u128 crossAb = Vu0::Cross(ac, ab);
        f32 dotCd = Vu0::ToFpuFloat(Vu0::Dot(crossCd, n.q));
        f32 dotAb = Vu0::ToFpuFloat(Vu0::Dot(crossAb, n.q));
        outParams[0] = dotCd / normalSq;
        outParams[1] = dotAb / normalSq;
        if (Vu0::ToFloat(Vu0::Dot(ac, n.q)) < 0.0f) {
            n.q = Vu0::MulX(n.q, Vu0::Scalar(-1.0f));
        }
    }
    n = Vu0::NormalizeOr(n, Vu0::Vec::Of(g_unitZVector));
    Vu0::StoreX(*dist, Vu0::Dot(n.q, ac));
    Vu0::Q(*normal) = n.q;
}

// Finds where the segments p0-p1 and q0-q1 come closest, as FindClosestLineParams does for the lines; dir
// is x when they meet. Each param is cut to its segment on its own, so the points are only near the closest
// when the lines' lie beyond both segments.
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
    u128 offset = Vu0::MulXSum4(pointP0, weightP0, pointP1, weightP1, pointQ0, weightQ0, pointQ1, weightQ1).q;
    Vu0::Q(*dir) = offset;
    const Vec4* fallback = &g_unitXVector;
    u128 length = Vu0::Length(offset);
    if (Vu0::ToFpuFloat(length) < 0.0001f) {
        *dir = *fallback;
    } else {
        Vu0::Q(*dir) = Vu0::DivX(offset, length);
    }
    Vu0::StoreX(*dist, length);
}

// The heading of a vector and its elevation above the xy plane, each optional.
void ConvertVectorToWrappedAngles(Vec4* v, f32* heading, f32* elevation)
{
    if (heading) {
        *heading = WrapAngle(ArctangentOfRatio(v->y, v->x));
    }
    if (elevation) {
        f32 flatLength = Fpu::Sqrt(v->x * v->x + v->y * v->y);
        *elevation = WrapAngle(ArctangentOfRatio(v->z, flatLength));
    }
}

// The spin of a rotation given by Euler angles (BuildEulerRotationMatrix) that change at rates: rates.x
// about the x axis as the turns about y and z carry it, rates.y about the y axis as the one about z
// does, and rates.z about z.
void ConvertEulerRatesToSpin(Vec3* angles, Vec3* rates, Vec3* out)
{
    struct {
        SinCos aboutY;
        SinCos aboutZ;
    } turns;
    ComputeSinCos(angles->y, &turns.aboutY.sine, &turns.aboutY.cosine);
    ComputeSinCos(angles->z, &turns.aboutZ.sine, &turns.aboutZ.cosine);
    out->x = turns.aboutY.cosine * turns.aboutZ.cosine * rates->x - turns.aboutZ.sine * rates->y;
    out->y = turns.aboutY.cosine * turns.aboutZ.sine * rates->x + turns.aboutZ.cosine * rates->y;
    out->z = -turns.aboutY.sine * rates->x + rates->z;
}

// The velocity that throws an object from `from` to `to` at a pitch, under the gravity of body (the world's
// when null). A pitch of 0 is straight at the target, or level at one below, and a quarter turn straight
// up. Returns 0 when no speed gets there.
s32 ComputeLaunchVelocityForPitch(f32 pitch, Vec4* from, Vec4* to, Vec4* out, Collider* body)
{
    Vec4 toTarget;
    f32 steepness = Sine(pitch);
    Vec4* gravity;
    if (body) {
        gravity = &body->gravity;
    } else {
        gravity = &g_currentWorld->gravity;
    }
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
    // it by: g t^2 / 2 = rise - distance tan(elevation)
    f32 drop = rise - distance * Tangent(elevation);
    f32 speed = gravity->z / (2.0f * drop);
    if (speed <= 0.0f) {
        return 0;
    }
    speed = Fpu::Sqrt(speed);
    f32 flatSpeed = distance * speed;
    speed = flatSpeed / Cosine(elevation);
    *out = toTarget;
    out->z = distance * Tangent(elevation);
    Vu0::Q(*out) = Vu0::MulX(Vu0::DivX(Vu0::Q(*out), Vu0::Length(Vu0::Q(*out))), Vu0::Scalar(speed));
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
    Vec4* gravity;
    if (body) {
        gravity = &body->gravity;
    } else {
        gravity = &g_currentWorld->gravity;
    }
    f32 accel = gravity->z;
    Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(*to), Vu0::Q(*from));
    if (fabsf(accel) < 1.0f) {
        // No gravity to speak of: straight at it
        u128 speedVec = Vu0::Scalar(speed);
        u128 direction = Vu0::NormalizeOr(Vu0::Q(toTarget), Vu0::Q(g_zeroVector));
        Vu0::Q(*out) = Vu0::MulX(direction, speedVec);
        return 1;
    }
    f32 minRise = 0.0f;
    f32 height = toTarget.z;
    f32 speedSq = speed * speed;
    toTarget.z = 0.0f;
    f32 rise = MaxF(height, minRise);
    f32 accelRise = accel * rise;
    u128 flatLength = Vu0::Length(Vu0::Q(toTarget));
    f32 riseSq = rise * rise;
    f32 quarterAccel = accel * 0.25f;
    f32 distance = Vu0::ToFpuFloat(flatLength);
    f32 quadB = accelRise + speedSq;
    f32 distanceSq = distance * distance;
    {
        Vec4 flat = toTarget;
        Vu0::Q(toTarget) = Vu0::DivX(Vu0::Q(flat), flatLength);
    }
    f32 quadA = accel * quarterAccel;
    f32 discriminant = (-quadB) * (-quadB) - quadA * ((distanceSq + riseSq) * 4.0f);
    if (discriminant < 0.0f) {
        return 0;
    }
    discriminant = Fpu::Sqrt(discriminant);
    f32 twoA = 2.0f * quadA;
    f32 upper = quadB + discriminant;
    f32 lower = quadB - discriminant;
    f32 firstRoot = lower / twoA;
    f32 secondRoot = upper / twoA;
    f32 time;
    if (firstRoot > 0.0f) {
        time = firstRoot;
    } else if (secondRoot > 0.0f) {
        time = secondRoot;
    } else {
        return 0;
    }
    time = Fpu::Sqrt(time);
    Vu0::Q(toTarget) = Vu0::MulX(Vu0::Q(toTarget), Vu0::Scalar(distance / time));
    f32 upSpeed = (rise - accel * (time * 0.5f) * time) / time;
    out->x = toTarget.x;
    out->y = toTarget.y;
    out->z = upSpeed;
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
    u128 vector = Vu0::Q(*v);
    f32 length = Vu0::ToFloat(Vu0::Length(vector));
    if (max < length) {
        Vec4 scale;
        Vu0::Q(scale) = Vu0::FromFloat(max / length);
        Vu0::Q(*out) = Vu0::MulX(vector, Vu0::Q(scale));
    } else if (v != out) {
        Vu0::Q(*out) = vector;
    }
}
