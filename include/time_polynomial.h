// SPDX-License-Identifier: CC0-1.0
// A quadratic in time, three floats: UpdateTreasureChest scales by one (treasure_chest.h), a trail's alpha
// over a point's age is one (trail_ribbon.cpp), and an object pool's reach is one of the distance
// to its target (object_pool.h). Written for this project from what the game's code does.
#ifndef TIME_POLYNOMIAL_H
#define TIME_POLYNOMIAL_H

#include "common.h"

// x + t * (y + t * z) (Eval).
struct TimePolynomial {
    f32 x, y, z;

    f32 Eval(f32 t) { return x + t * (y + t * z); }
};

#endif
