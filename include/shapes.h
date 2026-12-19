// SPDX-License-Identifier: CC0-1.0
// The small shapes many files declare for themselves: blocks of four words, quadratics, vectors and
// matrices of floats, and a color. A word, doubleword or pointer at any address is
// unaligned_word.h's.
//
// The alignment is part of each shape: a 16-aligned block moves whole, a 4-aligned one a word at a
// time, and a packed one may sit at any address. Data takes the shape whose alignment it has, never
// another of the same size. The 16-aligned four floats and the three-row matrix are
// Vec4 and Mat3 (placed_object.h); this header does not repeat them.
#ifndef SHAPES_H
#define SHAPES_H

#include "common.h"

// Four raw words, 16-aligned: a quadword of a packet buffer (DMA, GIF and VIF data), or of a block
// laid out as another record's quadwords (InitSpawnRecord's shape defaults, the switched
// colliders' default data).
struct __attribute__((aligned(16))) Quad16 {
    s32 w[4];
};

// Four floats, 16-aligned, whose first is a union's member: the coefficients of a quadratic,
// constant first (x + t * (y + t * z): a ring's rows, the spawn block's size and opacity curves,
// MoveEmitterEffect's two curves), and the particles' low and high bounds (StepMovingParticles,
// MoveParticleSystem). What the union's other member was is not known.
struct __attribute__((aligned(16))) Quadratic16 {
    union {
        f32 x;
        u32 xBits;
    };
    f32 y;
    f32 z;
    f32 w;
};

// A quadratic in t, c[0] + t * (c[1] + t * c[2]) (Eval, or EvaluateQuadratic on the coefficients),
// padded to a 16-aligned quadword: the tuning curves of .data (agent.cpp, hacking_avatar.cpp, the
// path follower's and the effects' curves, the screen elements' slide) start on a 16-byte line,
// so a two-float range or a ramp before one is followed by padding.
struct __attribute__((aligned(16))) PaddedQuadratic {
    f32 c[3];
    f32 Eval(f32 t) const { return c[0] + t * (c[1] + t * c[2]); }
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

// A color built from its word by its file's static initializer (g_defaultOutlineColor,
// g_cameraDefaultFogColor).
struct BuiltRgba : AlignedRgba {
    BuiltRgba(u32 rgba) { word = rgba; }
};

// The outlines' color when their skin gives none of its own (DrawModelPart), and the one the hurt
// and charm tints blend from: 0x80101010 (defined and built at startup in placed_object_model.cpp).
extern BuiltRgba g_defaultOutlineColor;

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

// A Mat4A and the 0x30 zero bytes after it, which one label holds: the 4x4 identity's.
struct PaddedMat4A {
    Mat4A m;
    f32 zeros[12];          // read by nothing
};

typedef char check_Quadratic16[sizeof(Quadratic16) == 0x10 && __alignof__(Quadratic16) == 16 ? 1 : -1];
typedef char check_Quad16[sizeof(Quad16) == 0x10 && __alignof__(Quad16) == 16 ? 1 : -1];
typedef char check_Quad4[sizeof(Quad4) == 0x10 && __alignof__(Quad4) == 4 ? 1 : -1];
typedef char check_Rgba[sizeof(Rgba) == 4 && __alignof__(Rgba) == 1 ? 1 : -1];
typedef char check_AlignedRgba[sizeof(AlignedRgba) == 4 && __alignof__(AlignedRgba) == 4 ? 1 : -1];
typedef char check_BuiltRgba[sizeof(BuiltRgba) == 4 && __alignof__(BuiltRgba) == 4 ? 1 : -1];
typedef char check_Vec3[sizeof(Vec3) == 0xC ? 1 : -1];
typedef char check_Vec4U[sizeof(Vec4U) == 0x10 && __alignof__(Vec4U) == 4 ? 1 : -1];
typedef char check_Mat3U[sizeof(Mat3U) == 0x30 && __alignof__(Mat3U) == 4 ? 1 : -1];
typedef char check_Mat4[sizeof(Mat4) == 0x40 && __alignof__(Mat4) == 4 ? 1 : -1];
typedef char check_Mat4A[sizeof(Mat4A) == 0x40 && __alignof__(Mat4A) == 16 ? 1 : -1];
typedef char check_PaddedMat4A[sizeof(PaddedMat4A) == 0x70 ? 1 : -1];

#endif
