// SPDX-License-Identifier: CC0-1.0
// Quadratics, plain and clamped to a range.
#ifndef CLAMPED_QUADRATIC_H
#define CLAMPED_QUADRATIC_H

#include "common.h"
#include "chest_hunt_manager.h"
#include "value_range.h"
#include "functions/math_helpers.h"

// The coefficients of a quadratic in t: a + b t + c t^2.
typedef BlendQuad QuadraticCoeffs;

struct ClampedQuadratic {
    static f32 Eval(const QuadraticCoeffs* p, f32 t)
    {
        return p->a + t * (p->b + t * p->c);
    }
    static f32 Eval(const Vec4* p, f32 t)
    {
        return p->x + t * (p->y + t * p->z);
    }
    static void Clamp(f32& c, f32 v, const ValueRange* r)
    {
        f32 lo = r->lo;
        f32 hi = r->hi;
        if (v < lo) {
            c = lo;
        } else if (hi < v) {
            c = hi;
        } else {
            c = v;
        }
    }
    // Clamped to 0..1.
    static void Get(f32& c, const QuadraticCoeffs* p, f32 t)
    {
        Clamp(c, Eval(p, t), &g_unitRange);
    }
    static void Get(f32& c, const Vec4* p, f32 t)
    {
        Clamp(c, Eval(p, t), &g_unitRange);
    }
};

#endif
