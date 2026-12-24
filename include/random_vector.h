// SPDX-License-Identifier: CC0-1.0
// A random vector, for the push and spin of things thrown about.
#ifndef RANDOM_VECTOR_H
#define RANDOM_VECTOR_H

#include "common.h"
#include "vu0.h"
#include "functions/math_helpers.h"

// A random vector whose x, y and z are each between -limit and limit.
static inline u128 GetRandomVectorInCube(const f32& limit)
{
    f32 x = RandomFloatInRange(-limit, limit);
    f32 y = RandomFloatInRange(-limit, limit);
    f32 z = RandomFloatInRange(-limit, limit);
    return Vu0::FromFloats(x, y, z);
}

#endif
