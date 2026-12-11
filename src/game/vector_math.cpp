// SPDX-License-Identifier: CC0-1.0
// The file from 0x1ED650 to 0x1EE318 (no .rodata, .data or .bss of its own): the vector helpers
// (polar offsets and directions, perpendiculars, the angle between two vectors, the closest points
// of two segments, ballistic launch velocities, a length clamp). The range 0x1E88D0 to 0x1F2758 has
// one static initializer, warp_menu.cpp's at its end, and retail shows no padding or other file
// edge inside it, so it could have been one file; it is cut by role, and each cut is a choice
// (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a file"). Having no data, both its cuts
// could lie anywhere from 0x1ED558 to 0x1EE560 (mz_ruby_boss.cpp says why); they are where these
// helpers begin and end. Its name is ours, after its role.
#include "common.h"
#include "fpu.h"
#include "globals.h"
#include "asm_func.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "math_constants.h"

// What ComputeSinCos writes for ComputePolarOffset.
struct SinCos { f32 sine; f32 cosine; };

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern "C" f32 Arccosine(f32 x);
extern "C" f32 Sine(f32 x);
extern "C" f32 Cosine(f32 x);
extern "C" f32 Tangent(f32 x);

// Writes the vector (cos angle * scale, sin angle * scale, z).
void ComputePolarOffset(Vec3* out, f32 angle, f32 scale, f32 z)
{
    SinCos p;
    ComputeSinCos(angle, &p.sine, &p.cosine);
    out->x = p.cosine * scale;
    out->y = p.sine * scale;
    out->z = z;
}

// Writes the vector of length scale for a heading (first) and an elevation (second) angle.
void ComputeDirectionFromAngles(Vec3* out, f32 heading, f32 elevation, f32 scale)
{
    struct { SinCos heading; SinCos elevation; } turns;
    ComputeSinCos(heading, &turns.heading.sine, &turns.heading.cosine);
    ComputeSinCos(elevation, &turns.elevation.sine, &turns.elevation.cosine);
    out->x = turns.elevation.cosine * turns.heading.cosine * scale;
    out->y = turns.elevation.cosine * turns.heading.sine * scale;
    out->z = turns.elevation.sine * scale;
}

// Splits v into its part along axis and the rest; returns the dot product of v and axis.
f32 SplitVectorAlongAxis(const Vec4* v, const Vec4* axis, Vec4* along, Vec4* across)
{
    u128 dir = Vu0::Q(*axis);
    u128 vec = Vu0::Q(*v);
    u128 d = Vu0::Dot(vec, dir);
    Vu0::Vec a;
    a = Vu0::MulX(Vu0::Vec::Of(dir), Vu0::Vec::Of(d));
    if (along != 0) {
        Vu0::Q(*along) = a.q;
    }
    if (across != 0) {
        Vu0::Q(*across) = Vu0::Sub(vec, a.q);
    }
    return Vu0::ToFloatMoved(d);
}

// Builds two unit vectors perpendicular to dir and to each other: the first is dir crossed with
// hint (or with fallback when hint is nearly parallel to dir), the second dir crossed with the first.
void BuildPerpendicularPair(Vec4* dir, Vec4* out, const Vec4* hint, const Vec4* fallback)
{
    u128 d = Vu0::Q(*dir);
    u128 side = Vu0::Cross(Vu0::Q(*hint), d);
    if (Vu0::ToFloatMoved(Vu0::SelfDot(side)) < 0.0001f) {
        side = Vu0::Cross(Vu0::Q(*fallback), d);
    }
    u128 up = Vu0::Cross(d, side);
    Vu0::Q(out[0]) = Vu0::DivX(side, Vu0::Length(side));
    Vu0::Q(out[1]) = Vu0::DivX(up, Vu0::Length(up));
}

// Writes a unit vector perpendicular to v: crosses v with a copy whose two smaller-magnitude
// components are swapped (one negated), then normalizes the result.
void ComputeUnitPerpendicular(Vec4* v, Vec4* out)
{
    Vec4 w;
    f32 x = v->x;
    f32 y = v->y;
    f32 ax = __builtin_fabsf(x);
    f32 z = v->z;
    f32 ay = __builtin_fabsf(y);
    f32 az = __builtin_fabsf(z);
    // Pair v with a vector made from its two smaller components, so the cross product is never
    // near zero.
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
    u128 c = Vu0::Cross(Vu0::Q(*v), Vu0::Q(w));
    Vu0::Q(*out) = Vu0::DivX(c, Vu0::Length(c));
}

LINKER_REMNANT(func_001ED900);

// Gives the angle between a and b in radians (0 and the x axis in axis if either is almost zero),
// and the unit axis of the turn from a to b in axis (a perpendicular if they are parallel); axis
// may be null.
f32 ComputeAngleBetweenVectors(Vec4* a, Vec4* b, Vec4* axis)
{
    u128 va = Vu0::Length(Vu0::Q(*a));
    u128 vb = Vu0::Length(Vu0::Q(*b));
    f32 la = Vu0::ToFloatMoved(va);
    f32 lb = Vu0::ToFloat(vb);
    if (la < 0.0001f || lb < 0.0001f) {
        *axis = g_unitXVector;
        return 0.0f;
    }
    if (axis != 0) {
        u128 c = Vu0::Cross(Vu0::Q(*a), Vu0::Q(*b));
        Vu0::Q(*axis) = c;
        f32 len = Vu0::ToFloat(Vu0::Length(c));
        if (1e-8f < len) {
            Vu0::Q(*axis) = Vu0::MulX(c, Vu0::Scalar(1.0f / len));
        } else {
            ComputeUnitPerpendicular(a, axis);
        }
    }
    return Arccosine(Vu0::ToFloat(Vu0::Dot(Vu0::Q(*a), Vu0::Q(*b))) / (la * lb));
}

// Finds the closest approach of the two lines a to b and c to d: writes to out2 the parameters of
// the closest point on each line (both 0 where they are almost parallel), to dist the signed
// distance between the lines along their common normal, and to normal that unit normal (the z axis
// if it has no length), oriented to point from the first line toward the second.
void FindSegmentClosestParams(Vec4* a, Vec4* b, Vec4* c, Vec4* d, f32* out2, f32* dist, Vec4* normal)
{
    u128 v = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    u128 w = Vu0::Sub(Vu0::Q(*d), Vu0::Q(*c));
    u128 u = Vu0::Sub(Vu0::Q(*c), Vu0::Q(*a));
    Vu0::Vec n;
    n.q = Vu0::Cross(v, w);
    f32 len2 = Vu0::ToFloat(Vu0::Dot(n.q, n.q));
    // Parallel lines: no single closest pair; measure along the offset between them instead.
    if (len2 < 0.0001f) {
        out2[0] = out2[1] = 0.0f;
        n.q = u;
    } else {
        // Otherwise solve for both parameters and turn the normal toward the second line.
        u128 c1 = Vu0::Cross(u, w);
        u128 c2 = Vu0::Cross(u, v);
        f32 d1 = Vu0::ToFloatMoved(Vu0::Dot(c1, n.q));
        f32 d2 = Vu0::ToFloatMoved(Vu0::Dot(c2, n.q));
        out2[0] = d1 / len2;
        out2[1] = d2 / len2;
        if (Vu0::ToFloat(Vu0::Dot(u, n.q)) < 0.0f) {
            n.q = Vu0::MulX(n.q, Vu0::Scalar(-1.0f));
        }
    }
    n = Vu0::NormalizeOr(n, Vu0::Vec::Of(g_unitZVector));
    Vu0::StoreX(*dist, Vu0::Dot(n.q, u));
    Vu0::Q(*normal) = n.q;
}

// v clamped to [lo, hi].
static inline f32 ClampFloat(f32 v, f32 lo, f32 hi)
{
    f32 c;
    if (v < lo) {
        c = lo;
    } else if (hi < v) {
        c = hi;
    } else {
        c = v;
    }
    return c;
}

// The closest points of the segments p0-p1 and q0-q1, their fractions clamped to the segments:
// the direction from the first to the second into dir (the x axis when they meet) and the
// distance into dist.
void FindClosestPointsOnSegments(const Vec4* p0, const Vec4* p1, const Vec4* q0, const Vec4* q1, f32* st, f32* dist, Vec4* dir)
{
    FindSegmentClosestParams((Vec4*)p0, (Vec4*)p1, (Vec4*)q0, (Vec4*)q1, st, dist, dir);
    st[0] = ClampFloat(st[0], 0.0f, 1.0f);
    st[1] = ClampFloat(st[1], 0.0f, 1.0f);
    Vu0::Vec w0 = Vu0::Vec::Scalar(st[0] - 1.0f);
    Vu0::Vec pointP0 = Vu0::Vec::Of(*p0);
    Vu0::Vec w1 = Vu0::Vec::Scalar(-st[0]);
    Vu0::Vec pointP1 = Vu0::Vec::Of(*p1);
    Vu0::Vec w2 = Vu0::Vec::Scalar(1.0f - st[1]);
    Vu0::Vec pointQ0 = Vu0::Vec::Of(*q0);
    Vu0::Vec w3 = Vu0::Vec::Scalar(st[1]);
    Vu0::Vec pointQ1 = Vu0::Vec::Of(*q1);
    u128 d = Vu0::MulXSum4(pointP0, w0, pointP1, w1, pointQ0, w2, pointQ1, w3).q;
    Vu0::Q(*dir) = d;
    const Vec4* fallback = &g_unitXVector;
    u128 len = Vu0::Length(d);
    if (Vu0::ToFloatMoved(len) < 0.0001f) {
        *dir = *fallback;
    } else {
        Vu0::Q(*dir) = Vu0::DivX(d, len);
    }
    Vu0::StoreX(*dist, Vu0::ToBits(len));
}

// The angle of a vector in the xy plane and its elevation, both wrapped, written to heading and elevation (each
// only when not null).
void GetVectorAngles(Vec3* v, f32* heading, f32* elevation)
{
    if (heading)
        *heading = WrapAngle(ArctangentOfRatio(v->y, v->x));
    if (elevation) {
        f32 r = Fpu::Sqrt(v->x * v->x + v->y * v->y);
        *elevation = WrapAngle(ArctangentOfRatio(v->z, r));
    }
}

// Rotates vector b by the angles in angles->y (about the y axis) and angles->z (about the z axis)
// and writes the result to out [inference: an approximation that leaves b->z unscaled].
void RotateVectorByTwoAngles(Vec3* angles, Vec3* b, Vec3* out)
{
    struct { SinCos aboutY; SinCos aboutZ; } turns;
    ComputeSinCos(angles->y, &turns.aboutY.sine, &turns.aboutY.cosine);
    ComputeSinCos(angles->z, &turns.aboutZ.sine, &turns.aboutZ.cosine);
    out->x = turns.aboutY.cosine * turns.aboutZ.cosine * b->x - turns.aboutZ.sine * b->y;
    out->y = turns.aboutY.cosine * turns.aboutZ.sine * b->x + turns.aboutZ.cosine * b->y;
    out->z = -turns.aboutY.sine * b->x + b->z;
}

// The launch velocity from from to to under the gravity of body (the world's when null),
// its angle above the straight line by angle's sine of the way to vertical.
s32 ComputeBallisticLaunchVelocity(f32 angle, Vec4* from, Vec4* to, Vec4* out, Collider* body)
{
    Vec4 d;
    f32 h;
    f32 steepness = Sine(angle);
    Vec4* gravity;
    if (body != 0) {
        gravity = &body->gravity;
    } else {
        gravity = &g_currentWorld->gravity;
    }
    // Aim above the straight line to the target (never below level) by the given share of the way
    // to vertical, then find the speed at which gravity brings that arc down on the target.
    Vu0::Q(d) = Vu0::Sub(Vu0::Q(*to), Vu0::Q(*from));
    h = d.z;
    d.z = 0.0f;
    f32 dist = Vu0::ToFloat(Vu0::Length(Vu0::Q(d)));
    f32 a = ArctangentOfRatio(h, dist);
    if (a < 0.0f) {
        a = 0.0f;
    }
    f32 theta = a + (HALF_PI - a) * steepness;
    f32 e = h - dist * Tangent(theta);
    f32 q = gravity->z / (e + e);
    if (q <= 0.0f) {
        return 0;
    }
    q = Fpu::Sqrt(q);
    f32 flatSpeed = dist * q;
    q = flatSpeed / Cosine(theta);
    *out = d;
    out->z = dist * Tangent(theta);
    Vu0::Q(*out) = Vu0::MulX(Vu0::DivX(Vu0::Q(*out), Vu0::Length(Vu0::Q(*out))), Vu0::Scalar(q));
    return 1;
}

// The launch velocity that throws an object from `from` to `to` at the given speed under the
// gravity of body (the world's when null), into out: straight at the target when there is almost
// no gravity; else 0 when the speed cannot reach it.
s32 ComputeLaunchVelocityToPoint(f32 speed, Vec4* from, Vec4* to, Vec4* out, Collider* body)
{
    Vec4 d;
    Vec4* gravity;
    if (body != 0) {
        gravity = &body->gravity;
    } else {
        gravity = &g_currentWorld->gravity;
    }
    f32 grav = gravity->z;
    Vu0::Q(d) = Vu0::Sub(Vu0::Q(*to), Vu0::Q(*from));
    if (__builtin_fabsf(grav) < 1.0f) {
        u128 k = Vu0::Scalar(speed);
        u128 n = Vu0::NormalizeOr(Vu0::Q(d), Vu0::Q(g_zeroVector));
        Vu0::Q(*out) = Vu0::MulX(n, k);
        return 1;
    }
    // Solve for the squared flight time at this speed; the shorter flight (flatter arc) wins.
    f32 minRise = 0.0f;
    f32 h = d.z;
    f32 speedSq = speed * speed;
    d.z = 0.0f;
    f32 up = h >? minRise;
    f32 gu = grav * up;
    u128 lv = Vu0::Length(Vu0::Q(d));
    f32 up2 = up * up;
    f32 quarterGrav = grav * 0.25f;
    f32 dist = Vu0::ToFloatMoved(lv);
    f32 b = gu + speedSq;
    f32 dd = dist * dist;
    {
        Vec4 flat;
        Vu0::Q(flat) = Vu0::Q(d);
        Vu0::Q(d) = Vu0::DivX(Vu0::Q(flat), lv);
    }
    f32 c = grav * quarterGrav;
    f32 disc = (-b) * (-b) - c * ((dd + up2) * 4.0f);
    if (disc < 0.0f) {
        return 0;
    }
    disc = Fpu::Sqrt(disc);
    f32 den = c + c;
    f32 longer = b + disc;
    f32 shorter = b - disc;
    f32 firstRoot = shorter / den;
    f32 secondRoot = longer / den;
    f32 t;
    if (0.0f < firstRoot) {
        t = firstRoot;
    } else {
        if (!(0.0f < secondRoot)) {
            return 0;
        }
        t = secondRoot;
    }
    t = Fpu::Sqrt(t);
    // The horizontal speed covers the distance in that time; the vertical one makes up the rise
    // against gravity.
    Vu0::Q(d) = Vu0::MulX(Vu0::Q(d), Vu0::Scalar(dist / t));
    f32 z = (up - grav * (t * 0.5f) * t) / t;
    out->x = d.x;
    out->y = d.y;
    out->z = z;
    return 1;
}

// Forwards to ComputeBallisticLaunchVelocity.
void ForwardBallisticLaunchVelocity(f32 angle, Vec4* from, Vec4* to, Vec4* out, Collider* body)
{
    ComputeBallisticLaunchVelocity(angle, from, to, out, body);
}

// Writes v to out, scaled down to length max when it is longer.
void ClampVectorLength(Vec4* v, Vec4* out, f32 max)
{
    u128 q = Vu0::Q(*v);
    f32 len = Vu0::ToFloat(Vu0::Length(q));
    if (max < len) {
        Vec4 s;
        Vu0::Q(s) = Vu0::FromFloat(max / len);
        Vu0::Q(*out) = Vu0::MulX(q, Vu0::Q(s));
    } else if (v != out) {
        Vu0::Q(*out) = q;
    }
}
