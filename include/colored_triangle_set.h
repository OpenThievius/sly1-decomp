// SPDX-License-Identifier: CC0-1.0
// Class 0x8E (descriptor g_coloredTriangleSetClass, 0xA0 bytes), a direct child of 0x01: a single object
// (setup stores it in g_coloredTriangleSet) that loads a list of points, two ranges and five lists of
// index triples with a color each (LoadColoredTriangles). Written for this project from what
// the game's code does.
//
// Fields follow the parent's 0x34 bytes and end at the descriptor's size; they are named for
// what the code does with them; step 6 of the roadmap may rename them.
#ifndef COLORED_TRIANGLE_SET_H
#define COLORED_TRIANGLE_SET_H

#include "base_object.h"
#include "rounded_lerp.h"
#include "asm_functions.h"

struct BufferedStream;

// A point: x and the negated y from the stream, w 1; v is the whole quadword the transform takes.
union TrianglePoint {
    struct { f32 x; f32 y; f32 z; f32 w; };
    u128 v;
};

// Three indices.
struct TriangleIndices { s32 a; s32 b; s32 c; };

// A color, R G B A.
struct TriangleColor {
    u8 c[4];
    // The color packed in one word, as the GS takes it.
    u32 Rgba() const { return *(const u32*)this; }
    void SetRgba(u32 rgba) { *(u32*)this = rgba; }
    // Sets this color to `from` moved toward `to` by amount (DrawColoredTriangles' list 0).
    void Blend(const TriangleColor& from, const TriangleColor& to, f32 amount)
    {
        TriangleColor result;
        result.c[0] = RoundedLerp::Of(from.c[0], to.c[0], amount);
        result.c[1] = RoundedLerp::Of(from.c[1], to.c[1], amount);
        result.c[2] = RoundedLerp::Of(from.c[2], to.c[2], amount);
        result.c[3] = RoundedLerp::Of(from.c[3], to.c[3], amount);
        *this = result;
    }
};

// One list: its color (from FindAnimRecord, halved, or gray), the count and the triples.
struct TriangleList {
    TriangleColor col;      // 0x00
    s32 count;              // 0x04
    TriangleIndices* triangles; // 0x08
};

struct ColoredTriangleSet : BaseObject {
    s32 pointCount;         // 0x34: the number of points
    TrianglePoint* points;  // 0x38: the points
    u8 pad3C[0x40 - 0x3C];
    TrianglePoint boundsMin; // 0x40: the low corner, w 1.0 as each point's
    TrianglePoint boundsMax; // 0x50: the high corner, w 1.0
    f32 width;              // 0x60: boundsMax.x - boundsMin.x
    TriangleList lists[5];  // 0x64
};

typedef char check_ColoredTriangleSet[sizeof(ColoredTriangleSet) == 0xA0 ? 1 : -1];
typedef char check_TriangleList[sizeof(TriangleList) == 0x0C ? 1 : -1];

// The methods; a slot's function takes its class's object.
void InitColoredTriangles(ColoredTriangleSet* self);                       // class 0x8E's init method
void LoadColoredTriangles(ColoredTriangleSet* self, BufferedStream* stream); // class 0x8E's load method

#endif
