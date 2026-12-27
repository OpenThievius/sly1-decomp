// SPDX-License-Identifier: CC0-1.0
// The square root instruction of the EE's FPU.
#ifndef FPU_H
#define FPU_H

#include "common.h"

struct Fpu {
    // The square root of |x|. This FPU has no NaN or infinity: an overflow gives the largest float,
    // denormals are 0 and results round toward 0.
    static f32 Sqrt(f32 x)
    {
        f32 root;
        __asm__ volatile("sqrt.s %0, %1" : "=&f"(root) : "f"(x));
        return root;
    }
};

#endif
