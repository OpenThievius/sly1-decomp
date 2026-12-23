// SPDX-License-Identifier: CC0-1.0
// The red pulse of an outline while its object cannot be hit again: a wave blends the outline toward red, less
// and less as the pulse fades out.
#ifndef OUTLINE_PULSE_H
#define OUTLINE_PULSE_H

#include "common.h"
#include "shapes.h"

#define OUTLINE_PULSE_COLOR 0x800000A0  // dark red
#define OUTLINE_PULSE_RATE 10.0f        // the wave's, in radians a second

// Blends the default outline color toward another by weight.
inline void BlendOutlineColor(Rgba* outline, const Rgba& color, f32 weight)
{
    f32 rest = 1.0f - weight;
    outline->r = (u8)(rest * g_defaultOutlineColor.r + weight * color.r);
    outline->g = (u8)(rest * g_defaultOutlineColor.g + weight * color.g);
    outline->b = (u8)(rest * g_defaultOutlineColor.b + weight * color.b);
    outline->a = g_defaultOutlineColor.a;
}

#endif
