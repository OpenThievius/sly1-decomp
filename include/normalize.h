// SPDX-License-Identifier: CC0-1.0
// Making vectors unit length and getting the length they had, with a fallback in place of one shorter than 0.0001.
// Vu0::Normalize and Vu0::NormalizeOr (vu0.h) return the direction alone.
#ifndef NORMALIZE_H
#define NORMALIZE_H

#include "common.h"
#include "vu0.h"
#include "placed_object.h"

// Makes v unit length in place, or fallback; returns the length it had.
inline f32 NormalizeVector(Vec4& v, const Vec4& fallback)
{
    Vu0::Vec original = Vu0::Vec::Of(v);
    Vu0::Vec len = Vu0::Length(original);
    if (Vu0::ToFpuFloat(len) < 0.0001f) {
        v = fallback;
    } else {
        Vu0::Set(v, Vu0::DivX(original, len));
    }
    return Vu0::ToFpuFloat(len);
}

// Makes v unit length in place; returns the length it had, which must not be 0.
inline f32 NormalizeVector(Vec4& v)
{
    Vec4 original = v;
    Vu0::Vec len = Vu0::Length(Vu0::Vec::Of(original));
    Vu0::V(v) = Vu0::DivX(Vu0::Vec::Of(original), len);
    return Vu0::ToFpuFloat(len);
}

// Turns v level, at unit length; one that points straight up or down becomes fallback.
inline void FlattenDirection(Vec4& v, const Vec4& fallback)
{
    v.z = 0.0f;
    Vu0::Set(v, Vu0::NormalizeOr(Vu0::Vec::Of(v), Vu0::Vec::Of(fallback)));
}

// v at unit length, or fallback; stores the length of v.
inline Vu0::Vec NormalizeOrWithLength(Vu0::Vec v, Vu0::Vec fallback, f32& length)
{
    Vu0::Vec len = Vu0::Length(v);
    length = Vu0::ToFloat(len);
    if (length < 0.0001f) {
        return fallback;
    }
    return Vu0::DivX(v, len);
}

#endif
