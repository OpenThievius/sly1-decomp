// SPDX-License-Identifier: CC0-1.0
// A color (Rgba) that can be built from its word, its channels or another color; and the blends and fades of colors.
#ifndef GS_COLOR_H
#define GS_COLOR_H

#include "common.h"
#include "shapes.h"
#include "rounded_lerp.h"

// Blends each channel from a to b by t, rounded.
inline void LerpColor(Rgba* out, const Rgba& a, const Rgba& b, f32 t)
{
    Rgba r;
    r.r = RoundedLerp(a.r, b.r, t);
    r.g = RoundedLerp(a.g, b.g, t);
    r.b = RoundedLerp(a.b, b.b, t);
    r.a = RoundedLerp(a.a, b.a, t);
    *out = r;
}

// Halves a color level of 0 to 255, rounding up, for the GS, whose full level is 128.
inline s32 HalveColorLevel(s32 level)
{
    return (level + 1) >> 1;
}

// Halves an alpha the same way and puts it in its place, the top byte of a color's word.
inline u32 HalvedAlphaBits(u32 alpha)
{
    return ((alpha + 1) & 0x1FE) << 23;
}

// Fades a color by a blend: scales its alpha.
inline void FadeColorAlpha(Rgba* color, f32 blend)
{
    u8* alpha = &color->a;
    *alpha = (u8)((f32)*alpha * blend);
}

// A color built in place: from another color, with another alpha if given, from its word
// (r | g << 8 | b << 16 | a << 24) or from its channels.
struct GsColor : Rgba
{
    GsColor() {}
    GsColor(const GsColor& other) { *this = other; }
    GsColor(const Rgba& other) { *(Rgba*)this = other; }
    GsColor(u32 rgba) { *(u32*)this = rgba; }
    GsColor(const Rgba& color, u8 alpha)
    {
        *(Rgba*)this = color;
        a = alpha;
    }
    GsColor(u8 r_, u8 g_, u8 b_, u8 a_)
    {
        r = r_;
        g = g_;
        b = b_;
        a = a_;
    }

    // Returns the blend of two colors, channel by channel, rounded: from at t = 0, to at t = 1.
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

// GsColor::Blend for two plain colors (Rgba).
inline GsColor BlendColors(Rgba from, Rgba to, f32 t)
{
    GsColor blended;
    blended.r = RoundedLerp(from.r, to.r, t);
    blended.g = RoundedLerp(from.g, to.g, t);
    blended.b = RoundedLerp(from.b, to.b, t);
    blended.a = RoundedLerp(from.a, to.a, t);
    return blended;
}

#endif
