// SPDX-License-Identifier: CC0-1.0
// Blends two integers: t of the way (0 to 1) from one to the other, such that each integer between them
// gets an equal share and the far end is still reached.
#ifndef ROUNDED_LERP_H
#define ROUNDED_LERP_H

#include "common.h"

inline s32 RoundedLerp(s32 from, s32 to, f32 t)
{
    if (from == to) {
        return to;
    }
    if (from < to) {
        return from + (s32)(t * ((f32)to + 0.999f - (f32)from));
    }
    return to + (s32)((1.0f - t) * ((f32)from + 0.999f - (f32)to));
}

#endif
