// SPDX-License-Identifier: CC0-1.0
// A vector made unit length, or a fallback when it is shorter than 0.0001: as a value, or in
// place with its length given back as a float or as a quadword.
#ifndef NORMALIZE_H
#define NORMALIZE_H

#include "common.h"
#include "vu0.h"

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


// v made unit length in place, or fallback when shorter than 0.0001; returns its length.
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


// The same, giving the length as a quadword.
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
