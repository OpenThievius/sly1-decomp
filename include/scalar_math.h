// SPDX-License-Identifier: CC0-1.0
// Small scalar helpers.
#ifndef SCALAR_MATH_H
#define SCALAR_MATH_H

#include "common.h"

inline s32 MinInt(s32 a, s32 b) { return a < b ? a : b; }
inline s32 MaxInt(s32 a, s32 b) { return a >? b; }

inline f32 MinF(f32 a, f32 b) { return a <? b; }
inline f32 MaxF(f32 a, f32 b) { return a >? b; }
inline f32 Lesser(f32 a, f32 b) { return b <? a; }
inline f32 Greater(f32 a, f32 b) { return b >? a; }

// v clamped between lo and hi.
inline s32 ClampInt(s32 v, s32 lo, s32 hi)
{
    if (v < lo) {
        return lo;
    }
    if (hi < v) {
        return hi;
    }
    return v;
}

// The same for floats.
inline f32 ClampBetween(f32 v, f32 lo, f32 hi)
{
    if (v < lo)
        return lo;
    if (hi < v)
        return hi;
    return v;
}

// Exchanges two values.
template <class T> static inline void Swap(T& a, T& b)
{
    T swap = a;
    a = b;
    b = swap;
}

// The value a fraction t of the way from a to b.
inline f32 Lerp(f32 t, f32 a, f32 b)
{
    return (1.0f - t) * a + t * b;
}

#endif
