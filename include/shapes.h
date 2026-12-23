// SPDX-License-Identifier: CC0-1.0
// Small shapes many files use: blocks of four words, quadratics, vectors, matrices and colors, by
// alignment. The 16-aligned vector and rotation matrix are Vec4 and Mat3 (placed_object.h).
#ifndef SHAPES_H
#define SHAPES_H

#include "common.h"

// Four raw words, 16-aligned: a quadword of a packet, or of a record that is copied by the quadword.
struct __attribute__((aligned(16))) Quad16 {
    s32 w[4];
};

// Four floats, 16-aligned, by name or by index: the coefficients of a quadratic, x + t * (y + t * z), or a
// corner of a box.
struct __attribute__((aligned(16))) Quadratic16 {
    union {
        struct {
            f32 x;
            f32 y;
            f32 z;
            f32 w;
        };
        f32 c[4];
    };
};

// A quadratic, c[0] + t * (c[1] + t * c[2]), in a quadword of its own.
struct __attribute__((aligned(16))) PaddedQuadratic {
    f32 c[3];
    f32 Eval(f32 t) const { return c[0] + t * (c[1] + t * c[2]); }

    void Set(f32 constant, f32 linear, f32 square)
    {
        c[0] = constant;
        c[1] = linear;
        c[2] = square;
    }
};

// Four raw words at 4-byte alignment: the shape of Quad16 where the data is not 16-aligned.
struct Quad4 {
    s32 w[4];
};

// A color as the GS takes it: one byte a channel (red, green, blue, alpha), at any address. The
// channels are read and written by name or index, and the four together as one word, `word`
// (r | g << 8 | b << 16 | a << 24).
struct __attribute__((packed)) Rgba {
    union {
        struct {
            u8 r;
            u8 g;
            u8 b;
            u8 a;
        };
        u8 channel[4];      // r, g, b, a by index
        u32 word;
    };
};

// A color at a word's address, copied as one word (a screen fill's color).
struct __attribute__((aligned(4))) AlignedRgba : Rgba {
};

// A color built from its word at startup.
struct ConstructedRgba : AlignedRgba {
    ConstructedRgba(u32 rgba) { word = rgba; }
};

// The outlines' color unless a model has its own (placed_object_model.cpp).
extern ConstructedRgba g_defaultOutlineColor;

// Opaque and untinted: every channel at the GS's 1.0, so that a texture keeps its own colors.
#define COLOR_UNTINTED 0x80808080

// Three floats: a point or a direction without the fourth word.
struct Vec3 {
    f32 x;
    f32 y;
    f32 z;
};

// Four floats at 4-byte alignment: the shape of Vec4 where the data is not 16-aligned.
struct Vec4U {
    f32 x;
    f32 y;
    f32 z;
    f32 w;
};

// Three rows of four floats at 4-byte alignment: the shape of Mat3 where the code does not
// align it.
struct Mat3U {
    f32 m[3][4];
};

// Four rows of four floats at 4-byte alignment (the lit vertex packet).
struct Mat4 {
    f32 m[4][4];
};

// Four rows moved as quadwords: the layout of four Vec4 (the 16-aligned 4-row blocks).
struct __attribute__((aligned(16))) Mat4A {
    f32 m[4][4];
};

// The 4x4 identity matrix and the zeros after it.
struct PaddedMat4A {
    Mat4A m;
    f32 zeros[12];          // unused
};

typedef char check_Quadratic16[sizeof(Quadratic16) == 0x10 && __alignof__(Quadratic16) == 16 ? 1 : -1];
typedef char check_Quad16[sizeof(Quad16) == 0x10 && __alignof__(Quad16) == 16 ? 1 : -1];
typedef char check_Quad4[sizeof(Quad4) == 0x10 && __alignof__(Quad4) == 4 ? 1 : -1];
typedef char check_Rgba[sizeof(Rgba) == 4 && __alignof__(Rgba) == 1 ? 1 : -1];
typedef char check_AlignedRgba[sizeof(AlignedRgba) == 4 && __alignof__(AlignedRgba) == 4 ? 1 : -1];
typedef char check_ConstructedRgba[sizeof(ConstructedRgba) == 4 && __alignof__(ConstructedRgba) == 4 ? 1 : -1];
typedef char check_Vec3[sizeof(Vec3) == 0xC ? 1 : -1];
typedef char check_Vec4U[sizeof(Vec4U) == 0x10 && __alignof__(Vec4U) == 4 ? 1 : -1];
typedef char check_Mat3U[sizeof(Mat3U) == 0x30 && __alignof__(Mat3U) == 4 ? 1 : -1];
typedef char check_Mat4[sizeof(Mat4) == 0x40 && __alignof__(Mat4) == 4 ? 1 : -1];
typedef char check_Mat4A[sizeof(Mat4A) == 0x40 && __alignof__(Mat4A) == 16 ? 1 : -1];
typedef char check_PaddedMat4A[sizeof(PaddedMat4A) == 0x70 ? 1 : -1];

#endif
