// SPDX-License-Identifier: CC0-1.0
// A value range, two floats: IsInsideRange says whether a value is inside it, IsInsideAnyRange asks
// it of each range of an array, ClampToRange clamps a value to it (Clamp is the same clamp
// inlined, as trail_ribbon.cpp has it). Written for this project from what retail's code does.
//
// Ranges sit at Agent+0x738, in g_lateralOffsetRange, g_unitRange (the clamp of the g_currentLevel record's
// word 0x10, assist_controller.cpp) and eight times in PadRecord (pad_record.h). placed_object.cpp copies
// g_unitRange as one unaligned doubleword (a U64P, GetAimYawLimits and GetAimPitchLimits): that view stays the file's.
#ifndef VALUE_RANGE_H
#define VALUE_RANGE_H

#include "common.h"

f32 RandomFloatInRange(f32 lo, f32 hi);

struct ValueRange {
    f32 lo;                 // 0x00
    f32 hi;                 // 0x04

    f32 Clamp(f32 v)
    {
        f32 l = lo;
        f32 h = hi;
        if (v < l)
            v = l;
        else if (h < v)
            v = h;
        return v;
    }

    // The same clamp with its result in a variable of its own and both ends loaded before the
    // compare (StepSwampSkiff, MoveTumblingEffect): a different code from Clamp's, which changes v.
    f32 Limit(f32 v) const
    {
        f32 l = lo;
        f32 h = hi;
        f32 r;
        if (v < l)
            r = l;
        else if (h < v)
            r = h;
        else
            r = v;
        return r;
    }

    // The same clamp again, returning an end as soon as the value passes it (ResetPathFollower).
    f32 Bound(f32 v)
    {
        if (v < lo)
            return lo;
        if (hi < v)
            return hi;
        return v;
    }

    // Sets the range to the weighted sum of two ranges, end by end (ResetPathFollower).
    void Blend(f32 firstWeight, const ValueRange& first, f32 secondWeight, const ValueRange& second)
    {
        lo = firstWeight * first.lo + secondWeight * second.lo;
        hi = firstWeight * first.hi + secondWeight * second.hi;
    }

    // A random value in the range (RandomFloatInRange). Inlined, it reads hi through its own
    // this pointer, an address CSE and GCSE do not see as the caller's: a test of hi just before
    // keeps its value to its block (local-alloc's lowest free register), and reload's cse makes
    // the call's load a copy of it (LaunchChosenPoolObject's spin: lwc1 $f1, then mov.s $f13,$f1).
    f32 Random() const { return RandomFloatInRange(lo, hi); }
};

typedef char check_ValueRange[sizeof(ValueRange) == 8 ? 1 : -1];

extern ValueRange g_lateralOffsetRange;      // path_follower.cpp defines and reads it
extern ValueRange g_unitRange;               // math_helpers.cpp defines it (and g_signedUnitRange after it); placed_object.cpp, assist_controller.cpp, trail_ribbon.cpp

#endif
