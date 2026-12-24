// SPDX-License-Identifier: CC0-1.0
// A range of values, from lo to hi. IsInsideRange and IsInsideAnyRange test a value against one.
// RandomFraction and RandomSignedFraction draw from the two most common ranges, 0 to 1 and -1 to 1.
#ifndef VALUE_RANGE_H
#define VALUE_RANGE_H

#include "common.h"
#include "quadratic_curve.h"

struct ValueRange {
    union {
        struct {
            f32 lo;
            f32 hi;
        };
        f32 bounds[2];      // both, lo first
    };

    // v held within the range.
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

    // The same, worked out in v itself.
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

// A random value from 0 to 1.
inline f32 RandomFraction()
{
    const f32& lo = 0.0f;
    const f32& hi = 1.0f;
    return RandomFloatInRange(lo, hi);
}

// A random value from -1 to 1.
inline f32 RandomSignedFraction()
{
    const f32& lo = -1.0f;
    const f32& hi = 1.0f;
    return RandomFloatInRange(lo, hi);
}

typedef char check_ValueRange[sizeof(ValueRange) == 8 ? 1 : -1];

#endif
