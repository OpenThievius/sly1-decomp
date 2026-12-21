// SPDX-License-Identifier: CC0-1.0
// Small scalar helpers the game's files share: the lesser and greater of two values, a value
// clamped to a range, a linear blend and a quadratic.
#ifndef SCALAR_MATH_H
#define SCALAR_MATH_H

#include "common.h"

inline s32 MinInt(s32 a, s32 b) { return a < b ? a : b; }
inline s32 MaxInt(s32 a, s32 b) { return a >? b; }

// The lesser and the greater of two floats (g++'s <? and >?), and the same with the operands the
// other way round.
inline f32 MinF(f32 a, f32 b) { return a <? b; }
inline f32 MaxF(f32 a, f32 b) { return a >? b; }
inline f32 Lesser(f32 a, f32 b) { return b <? a; }
inline f32 Greater(f32 a, f32 b) { return b >? a; }

// v clamped between lo and hi.
inline f32 ClampBetween(f32 v, f32 lo, f32 hi)
{
    if (v < lo)
        return lo;
    if (hi < v)
        return hi;
    return v;
}

// The blend of a and b a fraction t of the way from a to b.
inline f32 Lerp(f32 t, f32 a, f32 b)
{
    return (1.0f - t) * a + t * b;
}

// The quadratic poly[0] + poly[1] z + poly[2] z^2.
inline f32 EvaluateQuadratic(const f32* poly, f32 z)
{
    return poly[0] + z * (poly[1] + z * poly[2]);
}

// The quadratic poly at z, clamped to range[0] to range[1].
inline f32 EvaluateClampedQuadratic(const f32* poly, const f32* range, f32 z)
{
    return ClampBetween(EvaluateQuadratic(poly, z), range[0], range[1]);
}

#endif
