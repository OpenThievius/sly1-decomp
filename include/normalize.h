// SPDX-License-Identifier: CC0-1.0
// Vectors made unit length, or a fallback in place of one shorter than 0.0001.
#ifndef NORMALIZE_H
#define NORMALIZE_H

#include "common.h"
#include "vu0.h"

// v made unit length, or fallback.
inline Vu0::Vec NormalizeOrElse(Vu0::Vec v, Vu0::Vec fallback)
{
    u128 len = Vu0::Length(v.q);
    Vu0::Vec r;
    if (Vu0::ToFloatFromGpr(len) < 0.0001f) {
        r = fallback;
    } else {
        r.q = Vu0::DivX(v.q, len);
    }
    return r;
}

// Makes v unit length in place, or fallback; returns its length.
inline f32 NormalizeVector(Vec4& v, const Vec4& fallback)
{
    u128 len = Vu0::Length(Vu0::Q(v));
    if (Vu0::ToFloat(len) < 0.0001f) {
        v = fallback;
    } else {
        Vu0::Set(v, Vu0::DivX(Vu0::Q(v), len));
    }
    return Vu0::ToFloatFromGpr(len);
}

// The same with the length in the x of a vector.
inline u128 NormalizeVectorOr(Vec4& v, const Vec4& fallback)
{
    u128 len = Vu0::Length(Vu0::Q(v));
    if (Vu0::ToFloat(len) < 0.0001f) {
        v = fallback;
    } else {
        Vu0::Q(v) = Vu0::DivX(Vu0::Q(v), len);
    }
    return len;
}

#endif
