// SPDX-License-Identifier: CC0-1.0
// Tests of a vector against zero.
#ifndef VECTOR_TESTS_H
#define VECTOR_TESTS_H

#include "common.h"
#include "libm.h"
#include "vu0.h"

// Whether each of v's x, y and z is closer to 0 than epsilon.
inline s32 IsVectorNegligible(u128 v, f32 epsilon)
{
    return fabsf(Vu0::ToFpuFloat(v)) < epsilon
        && fabsf(Vu0::ToFloatY(v)) < epsilon
        && fabsf(Vu0::ToFloatZ(v)) < epsilon;
}

#endif
