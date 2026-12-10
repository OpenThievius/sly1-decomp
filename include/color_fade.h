// SPDX-License-Identifier: CC0-1.0
// The 0x60-byte record DrawScreenFill and UpdateColorFade (effect_spawner.cpp) take as the first
// parameter (RemoveFromList takes it out of its list): a method table at +0, three colors and the
// times to go from the first to the second, hold the second and go to the third, then the
// start time. Written for this project from what retail's code does (matching/build/swarm/st3/groups.tsv,
// g1786). The views end at 0x60; no code shows the size.
#ifndef COLOR_FADE_H
#define COLOR_FADE_H

#include "shapes.h"

struct ColorFade;
typedef void (*DrawHook)(ColorFade* self, void* camera, s32 transform);

struct ColorFade {
    DrawHook* methods;      // 0x00: its method table (RunWorldFrameLists calls slot DRAW_HOOK_SLOT to draw it)
    u8 pad04[0x3C - 0x04];
    Rgba4 startColor;       // 0x3C: UpdateColorFade
    Rgba4 holdColor;        // 0x40
    Rgba4 endColor;         // 0x44
    f32 fadeInTime;         // 0x48: startColor to holdColor
    f32 holdTime;           // 0x4C
    f32 fadeOutTime;        // 0x50: holdColor to endColor
    f32 startTime;          // 0x54: UpdateColorFade subtracts it from the clock; StartColorFade sets it
    s32 mode;               // 0x58: 0 or 1; picks the request's mode (1 or 0x10)
    s32 running;            // 0x5C: StartColorFade sets 1, UpdateColorFade clears it at the end
};

#endif
