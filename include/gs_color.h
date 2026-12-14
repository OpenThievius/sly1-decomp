// SPDX-License-Identifier: CC0-1.0
// A color as the GS takes it, one byte a channel (r, g, b, a), and the channel-by-channel blend
// of two (RoundedLerp). The Binocucom's colors (binocucom.cpp) are these. Written for this project
// from what the game's code does.
#ifndef GS_COLOR_H
#define GS_COLOR_H

#include "common.h"
#include "rounded_lerp.h"

struct GsColor
{
    u8 r;
    u8 g;
    u8 b;
    u8 a;
    GsColor() {}
    GsColor(const GsColor& other) { *this = other; }
    GsColor(u8 r_, u8 g_, u8 b_, u8 a_) : r(r_), g(g_), b(b_), a(a_) {}

    // The four channels as one word, as the GS takes it.
    u32 Word() const { return *(const u32*)this; }

    // A blend of two colors, channel by channel.
    static GsColor Blend(GsColor from, GsColor to, f32 t)
    {
        GsColor blended;
        blended.r = RoundedLerp::Of(from.r, to.r, t);
        blended.g = RoundedLerp::Of(from.g, to.g, t);
        blended.b = RoundedLerp::Of(from.b, to.b, t);
        blended.a = RoundedLerp::Of(from.a, to.a, t);
        return blended;
    }
};

#endif
