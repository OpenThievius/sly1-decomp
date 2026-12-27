// SPDX-License-Identifier: CC0-1.0
// Tests of a vector against zero or another vector, and of a point against a line.
#ifndef VECTOR_TESTS_H
#define VECTOR_TESTS_H

#include "common.h"
#include "libm.h"
#include "placed_object.h"
#include "vu0.h"
#include "functions/global_tables.h"
#include "functions/math_helpers.h"

// Whether each of v's x, y and z is closer to 0 than epsilon.
inline s32 IsVectorNegligible(u128 v, f32 epsilon)
{
    return fabsf(Vu0::ToFpuFloat(v)) < epsilon
        && fabsf(Vu0::ToFloatY(v)) < epsilon
        && fabsf(Vu0::ToFloatZ(v)) < epsilon;
}

// Whether x, y and z of two vectors are each nearly equal (AreFloatsNearlyEqual).
inline s32 AreVectorsNearlyEqual(u128 a, u128 b, f32 tolerance)
{
    return AreFloatsNearlyEqual(Vu0::ToFpuFloat(a), Vu0::ToFpuFloat(b), tolerance)
        && AreFloatsNearlyEqual(Vu0::ToFloatY(a), Vu0::ToFloatY(b), tolerance)
        && AreFloatsNearlyEqual(Vu0::ToFloatZ(a), Vu0::ToFloatZ(b), tolerance);
}

// Which side of the line from start to end a point lies on, in the xy plane: negative on the left, the way angles grow.
inline f32 GetSideOfLine(const Vec4& start, const Vec4& end, const Vec4& point)
{
    Vu0::Vec normal = Vu0::Cross(Vu0::Sub(Vu0::Vec::Of(end), Vu0::Vec::Of(start)), Vu0::Vec::Of(g_unitZVector));
    return Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Vec::Of(point), Vu0::Vec::Of(start)), normal));
}

#endif
