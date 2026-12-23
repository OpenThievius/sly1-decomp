// SPDX-License-Identifier: CC0-1.0
// Quadratics of t: c[0] + c[1] t + c[2] t^2.
#ifndef QUADRATIC_CURVE_H
#define QUADRATIC_CURVE_H

#include "common.h"

struct QuadraticCurve {
    f32 c[3];

    f32 Eval(f32 t) const { return c[0] + t * (c[1] + t * c[2]); }

    void Set(f32 constant, f32 linear, f32 quadratic)
    {
        c[0] = constant;
        c[1] = linear;
        c[2] = quadratic;
    }
};

// One in a quadword of its own.
struct __attribute__((aligned(16))) PaddedQuadratic {
    f32 c[3];

    f32 Eval(f32 t) const { return c[0] + t * (c[1] + t * c[2]); }

    void Set(f32 constant, f32 linear, f32 quadratic)
    {
        c[0] = constant;
        c[1] = linear;
        c[2] = quadratic;
    }
};

#endif
