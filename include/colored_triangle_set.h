// SPDX-License-Identifier: CC0-1.0
// The raccoon logo, Sly's calling card: a raccoon's head in triangles, which the wipe between levels
// closes into.
#ifndef COLORED_TRIANGLE_SET_H
#define COLORED_TRIANGLE_SET_H

#include "base_object.h"
#include "rounded_lerp.h"
#include "shapes.h"
#include "asm_functions.h"

struct BufferedStream;

// A point on the screen, y down.
union LogoPoint {
    struct { f32 x; f32 y; f32 z; f32 w; };
    u128 v;
};

// A triangle, by its points' indexes.
struct LogoTriangle {
    s32 a;
    s32 b;
    s32 c;
};

struct LogoColor : Rgba {
    // Sets this color to from moved toward to by amount.
    void Blend(const LogoColor& from, const LogoColor& to, f32 amount)
    {
        LogoColor result;
        result.r = RoundedLerp(from.r, to.r, amount);
        result.g = RoundedLerp(from.g, to.g, amount);
        result.b = RoundedLerp(from.b, to.b, amount);
        result.a = RoundedLerp(from.a, to.a, amount);
        *this = result;
    }
};

// A part of the logo in one color.
struct LogoTriangleList {
    LogoColor col;
    s32 count;
    LogoTriangle* triangles;
};

enum LogoPart {
    LOGO_PART_SCREEN,       // what surrounds the head
    LOGO_PART_MASK,
    LOGO_PART_NOSE,
    LOGO_PART_EYES,
    LOGO_PART_MUZZLE,
    LOGO_PART_COUNT
};

struct RaccoonLogo : BaseObject {
    s32 pointCount;
    LogoPoint* points;
    LogoPoint boundsMin;
    LogoPoint boundsMax;
    f32 width;
    LogoTriangleList lists[LOGO_PART_COUNT]; // by LogoPart
};

typedef char check_RaccoonLogo[sizeof(RaccoonLogo) == 0xA0 ? 1 : -1];
typedef char check_LogoTriangleList[sizeof(LogoTriangleList) == 0x0C ? 1 : -1];

#endif
