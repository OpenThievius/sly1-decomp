// SPDX-License-Identifier: CC0-1.0
// An integer taken a fraction t (0 to 1) of the way from `from` to `to`, the span widened by
// 0.999 so that the truncation still reaches the far end: how the game blends a color's channels
// (BinocucomColor::Blend, BlendColor::Blend) and draws a count between two bounds by the assist
// level (assist_controller.cpp). Written for this project from what retail's code does.
#ifndef ROUNDED_LERP_H
#define ROUNDED_LERP_H

#include "common.h"

struct RoundedLerp {
    static s32 Of(s32 from, s32 to, f32 t)
    {
        if (from == to) {
            return to;
        }
        if (from < to) {
            return from + (s32)(t * ((f32)to + 0.999f - (f32)from));
        }
        return to + (s32)((1.0f - t) * ((f32)from + 0.999f - (f32)to));
    }
};

#endif
