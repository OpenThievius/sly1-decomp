// SPDX-License-Identifier: CC0-1.0
// Class 0x8E (descriptor g_coloredTriangleSetClass, 0xA0 bytes), a direct child of 0x01: a single object
// (setup stores it in g_coloredTriangleSet) that loads a list of points, two ranges and five lists of
// index triples with a color each (LoadColoredTriangles). Written for this project from what
// retail's code does (matching/config/us/classes.tsv).
//
// Fields follow the parent's 0x34 bytes and end at the descriptor's size; they are named for
// what the code does with them; step 6 of the roadmap may rename them.
#ifndef COLORED_TRIANGLE_SET_H
#define COLORED_TRIANGLE_SET_H

#include "base_object.h"
#include "rounded_lerp.h"

struct BufferedStream;

// A point: x and the negated y from the stream, w 1.
struct TrianglePoint { f32 x; f32 y; f32 z; f32 w; };

// Three indices.
struct TriangleIndices { s32 a; s32 b; s32 c; };

// A color, R G B A.
struct TriangleColor {
    u8 c[4];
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
    f32 minX;               // 0x40
    f32 minY;               // 0x44
    u8 pad48[0x4C - 0x48];
    f32 minW;               // 0x4C: 1.0: the w of the low corner (minX, minY, -, minW), as each point's
    f32 maxX;               // 0x50
    f32 maxY;               // 0x54
    u8 pad58[0x5C - 0x58];
    f32 maxW;               // 0x5C: 1.0: the w of the high corner
    f32 width;              // 0x60: maxX - minX
    TriangleList lists[5];  // 0x64
};

typedef char check_ColoredTriangleSet[sizeof(ColoredTriangleSet) == 0xA0 ? 1 : -1];
typedef char check_TriangleList[sizeof(TriangleList) == 0x0C ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitColoredTriangles(ColoredTriangleSet* self);                       // class 0x8E's init method
void LoadColoredTriangles(ColoredTriangleSet* self, BufferedStream* stream); // class 0x8E's load method

#endif
