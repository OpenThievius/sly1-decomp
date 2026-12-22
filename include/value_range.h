// SPDX-License-Identifier: CC0-1.0
// A range of values, from lo to hi. IsInsideRange and IsInsideAnyRange test a value against one.
#ifndef VALUE_RANGE_H
#define VALUE_RANGE_H

#include "common.h"

struct ValueRange {
    f32 lo;
    f32 hi;

    // Clamp, Limit and Bound: v held within the range.
    f32 Clamp(f32 v)
    {
        f32 l = lo;
        f32 h = hi;
        if (v < l) {
            v = l;
        } else if (h < v) {
            v = h;
        }
        return v;
    }

    f32 Limit(f32 v) const
    {
        f32 l = lo;
        f32 h = hi;
        f32 r;
        if (v < l) {
            r = l;
        } else if (h < v) {
            r = h;
        } else {
            r = v;
        }
        return r;
    }

    f32 Bound(f32 v)
    {
        if (v < lo) {
            return lo;
        }
        if (hi < v) {
            return hi;
        }
        return v;
    }

    void Set(f32 l, f32 h)
    {
        lo = l;
        hi = h;
    }

    // Sets the range to the weighted sum of two others.
    void Blend(f32 firstWeight, const ValueRange& first, f32 secondWeight, const ValueRange& second)
    {
        lo = firstWeight * first.lo + secondWeight * second.lo;
        hi = firstWeight * first.hi + secondWeight * second.hi;
    }

    // A random value in the range.
    f32 Random() const;
};

#include "functions/math_helpers.h"

inline f32 ValueRange::Random() const { return RandomFloatInRange(lo, hi); }

typedef char check_ValueRange[sizeof(ValueRange) == 8 ? 1 : -1];

#endif
