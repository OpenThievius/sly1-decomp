// SPDX-License-Identifier: CC0-1.0
// A color (Rgba) built from its four channels, and the channel-by-channel blend of two
// (RoundedLerp). The Binocucom's colors (binocucom.cpp) are these.
#ifndef GS_COLOR_H
#define GS_COLOR_H

#include "common.h"
#include "shapes.h"
#include "rounded_lerp.h"

struct GsColor : Rgba
{
    GsColor() {}
    GsColor(const GsColor& other) { *this = other; }
    GsColor(u8 r_, u8 g_, u8 b_, u8 a_)
    {
        r = r_;
        g = g_;
        b = b_;
        a = a_;
    }

    // A blend of two colors, channel by channel.
    static GsColor Blend(GsColor from, GsColor to, f32 t)
    {
        GsColor blended;
        blended.r = RoundedLerp(from.r, to.r, t);
        blended.g = RoundedLerp(from.g, to.g, t);
        blended.b = RoundedLerp(from.b, to.b, t);
        blended.a = RoundedLerp(from.a, to.a, t);
        return blended;
    }
};

#endif
