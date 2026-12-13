// SPDX-License-Identifier: CC0-1.0
// The square root as the game computes it: one sqrt.s, written in place as an inline-assembly
// helper, so the compiler never moves code past it. Written for this project. (max and min need
// none: they are g++'s `>?` and `<?` operators.)
#ifndef FPU_H
#define FPU_H

#include "common.h"

struct Fpu {
    // Computes: sqrt(x) in single precision. The EE's FPU is not IEEE: sqrt.s of a negative input
    // sets the invalid flag and returns the square root of its absolute value (never NaN), and
    // there is no infinity or NaN anywhere (overflow gives the largest finite float, denormals
    // are zero, rounding is toward zero). A port that must behave the same uses sqrt(fabs(x)).
    static f32 Sqrt(f32 x)
    {
        f32 r;
        __asm__ volatile("sqrt.s %0, %1" : "=&f"(r) : "f"(x));
        return r;
    }
};

#endif
