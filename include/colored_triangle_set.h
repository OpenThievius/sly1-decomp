// SPDX-License-Identifier: CC0-1.0
// ColoredTriangleSet (descriptor g_coloredTriangleSetClass, 0xA0 bytes), a direct child of
// BaseObject: a single object (setup stores it in g_coloredTriangleSet) that loads a list of
// points, two ranges and five lists of index triples with a color each (LoadColoredTriangles).
//
// Fields follow the parent's 0x34 bytes and end at the descriptor's size; they are named for
// what the code does with them; step 6 of the roadmap may rename them.
#ifndef COLORED_TRIANGLE_SET_H
#define COLORED_TRIANGLE_SET_H

#include "base_object.h"
#include "rounded_lerp.h"
#include "shapes.h"
#include "asm_functions.h"

struct BufferedStream;

// A point: x and the negated y from the stream, w 1; v is the whole quadword the transform takes.
union TrianglePoint {
    struct { f32 x; f32 y; f32 z; f32 w; };
    u128 v;
};

// Three indices.
struct TriangleIndices { s32 a; s32 b; s32 c; };

// A color of a triangle list, and the blend of two.
struct TriangleColor : Rgba {
    // Sets this color to `from` moved toward `to` by amount (DrawColoredTriangles' list 0).
    void Blend(const TriangleColor& from, const TriangleColor& to, f32 amount)
    {
        TriangleColor result;
        result.r = RoundedLerp(from.r, to.r, amount);
        result.g = RoundedLerp(from.g, to.g, amount);
        result.b = RoundedLerp(from.b, to.b, amount);
        result.a = RoundedLerp(from.a, to.a, amount);
        *this = result;
    }
};

// One list: its color (from FindAnimRecord, halved, or gray), the count and the triples.
struct TriangleList {
    TriangleColor col;
    s32 count;
    TriangleIndices* triangles;
};

#define TRIANGLE_SET_LIST_COUNT 5           // ColoredTriangleSet::lists

struct ColoredTriangleSet : BaseObject {
    s32 pointCount;         // the number of points
    TrianglePoint* points;  // the points
    TrianglePoint boundsMin; // the low corner, w 1.0 as each point's
    TrianglePoint boundsMax; // the high corner, w 1.0
    f32 width;              // boundsMax.x - boundsMin.x
    TriangleList lists[TRIANGLE_SET_LIST_COUNT];
};

typedef char check_ColoredTriangleSet[sizeof(ColoredTriangleSet) == 0xA0 ? 1 : -1];
typedef char check_TriangleList[sizeof(TriangleList) == 0x0C ? 1 : -1];

#endif
