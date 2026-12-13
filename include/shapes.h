// SPDX-License-Identifier: CC0-1.0
// The small shapes many files declare for themselves: blocks of four words, vectors and
// matrices of floats, an unaligned word and a color. Written for this project from what
// retail's code does with them.
//
// The alignment is part of each shape: GCC 2.95 copies a 16-aligned block with lq/sq, a
// 4-aligned one with four lw/sw, a packed one with lwl/lwr (ldl/ldr for a doubleword), and it
// gives a 16-aligned local a 16-aligned stack slot. So a view takes the shape whose alignment
// it has, never another one of the same size. The 16-aligned four floats and the three-row
// matrix are Vec4 and Mat3 (placed_object.h); this header does not repeat them.
#ifndef SHAPES_H
#define SHAPES_H

#include "common.h"

// Four words moved as one quadword (the 105 views of this shape that copy with lq/sq).
struct __attribute__((aligned(16))) Quad16 {
    s32 w[4];               // 0x00
};

// The coefficients of a quadratic, constant first (c.x + t * (c.y + t * c.z)): four floats,
// 16-aligned. Its first float is a union's member, which retail's brace initializers show: the
// compiler puts a CLOBBER of a union member's storage before its non-zero initializer's store,
// and the scheduler orders the object's other stores around it (matching/docs/toolchain/large-functions.md,
// "A brace initializer's union member is a CLOBBER": a ring's rows, the spawn block's first and
// last vectors, MoveEmitterEffect's two curves). What the union's other member was is not known.
struct __attribute__((aligned(16))) Quadratic16 {
    union {
        f32 x;              // 0x00
        u32 xBits;
    };
    f32 y;                  // 0x04
    f32 z;                  // 0x08
    f32 w;                  // 0x0C
};

// A quadratic in t, c[0] + t * (c[1] + t * c[2]), as the three coefficients its readers pass as an
// f32* (agent.cpp's EvaluateQuadratic, the hacking avatar's step curve), padded to a 16-aligned
// quadword like Quadratic16: retail's .data puts each on a 16-byte line (agent.cpp,
// hacking_avatar.cpp).
struct __attribute__((aligned(16))) PaddedQuadratic {
    f32 c[3];               // 0x00
};

// Four words moved one by one (the views that copy with four lw/sw).
struct Quad4 {
    s32 w[4];               // 0x00
};

// Sixteen bytes at an address the code does not trust to be aligned: two doublewords, as the
// views read them (ldl/ldr).
struct __attribute__((packed)) QuadP {
    u64 lo;                 // 0x00
    u64 hi;                 // 0x08
};

// One word read and written with lwl/lwr (a color or a key at an unaligned address).
struct __attribute__((packed)) U32P {
    u32 v;                  // 0x00
};

// A pointer stored with swl/swr, as U32P does a word: the view a site casts a pointer field to
// so the store is unaligned. Generic by design: each site writes a field of its own type through
// it, and the field keeps that type (MemoryCard::saveSlot's CardSlot* in ResetGameSession,
// CounterCaption::target's s32* in StartHackingAvatar, BinocucomScreen::sequence in
// SetChestHuntState and ShowSequenceOnBinocucomScreen, WarpPageList::current's WarpPage* in
// StartWarpPage).
struct __attribute__((packed)) PtrP {
    void* v;                // 0x00: the pointer, of the type of the field the site casts
};

// A doubleword read and written with ldl/ldr (GetAimYawLimits, SetVertexTexCoord, SetConeVolumeRange).
struct __attribute__((packed)) U64P {
    u64 v;                  // 0x00
};

// A color, one byte per channel (g_defaultOutlineColor, g_binocucomBlue, g_binocucomDarkBlue and the views of them).
struct Rgba4 {
    u8 r;                   // 0x00
    u8 g;                   // 0x01
    u8 b;                   // 0x02
    u8 a;                   // 0x03
};

// The alpha (byte 3, the top byte of the word) of a color held as a word or as four bytes.
inline u8& ColorAlpha(void* color) { return ((Rgba4*)color)->a; }

// A color as its four channels or as one word (r | g << 8 | b << 16 | a << 24), built from the
// word.
struct ColorWord {
    union {
        struct { u8 r, g, b, a; };
        u32 rgba;
        Rgba4 color;
    };
    ColorWord(u32 v) { rgba = v; }
};

// The outlines' color when their skin gives none of its own (DrawModelPart), and the one the hurt
// and charm tints blend from: 0x80101010 (defined and built at startup in placed_object_model.cpp).
extern ColorWord g_defaultOutlineColor;

// Three floats: a point or a direction without the fourth word (24 views).
struct Vec3 {
    f32 x;                  // 0x00
    f32 y;                  // 0x04
    f32 z;                  // 0x08
};

// Four floats at 4-byte alignment (the 26 views that are not Vec4: lwc1/swc1 one by one).
struct Vec4U {
    f32 x;                  // 0x00
    f32 y;                  // 0x04
    f32 z;                  // 0x08
    f32 w;                  // 0x0C
};

// Three rows of four floats at 4-byte alignment: the shape of Mat3 where the code does not
// align it.
struct Mat3U {
    f32 m[3][4];            // 0x00
};

// Four rows of four floats at 4-byte alignment (the lit vertex packet: all the 4-row views are
// 4-aligned).
struct Mat4 {
    f32 m[4][4];            // 0x00
};

// Four rows moved as quadwords: the layout of four Vec4 (the 16-aligned 4-row blocks).
struct __attribute__((aligned(16))) Mat4A {
    f32 m[4][4];            // 0x00
};

// A Mat4A and the 0x30 zero bytes after it, which one label holds: the 4x4 identity's.
struct PaddedMat4A {
    Mat4A m;                // 0x00
    f32 zeros[12];          // 0x40: read by nothing
};

typedef char check_Quadratic16[sizeof(Quadratic16) == 0x10 && __alignof__(Quadratic16) == 16 ? 1 : -1];
typedef char check_Quad16[sizeof(Quad16) == 0x10 && __alignof__(Quad16) == 16 ? 1 : -1];
typedef char check_Quad4[sizeof(Quad4) == 0x10 && __alignof__(Quad4) == 4 ? 1 : -1];
typedef char check_QuadP[sizeof(QuadP) == 0x10 && __alignof__(QuadP) == 1 ? 1 : -1];
typedef char check_U32P[sizeof(U32P) == 4 && __alignof__(U32P) == 1 ? 1 : -1];
typedef char check_U64P[sizeof(U64P) == 8 && __alignof__(U64P) == 1 ? 1 : -1];
typedef char check_Rgba4[sizeof(Rgba4) == 4 ? 1 : -1];
typedef char check_Vec3[sizeof(Vec3) == 0xC ? 1 : -1];
typedef char check_Vec4U[sizeof(Vec4U) == 0x10 && __alignof__(Vec4U) == 4 ? 1 : -1];
typedef char check_Mat3U[sizeof(Mat3U) == 0x30 && __alignof__(Mat3U) == 4 ? 1 : -1];
typedef char check_Mat4[sizeof(Mat4) == 0x40 && __alignof__(Mat4) == 4 ? 1 : -1];
typedef char check_Mat4A[sizeof(Mat4A) == 0x40 && __alignof__(Mat4A) == 16 ? 1 : -1];
typedef char check_PaddedMat4A[sizeof(PaddedMat4A) == 0x70 ? 1 : -1];

// The 4x4 identity, in .rodata (global_tables.cpp defines it): effect_spawner, range_record,
// particle_system and point_graph copy its matrix as a starting transform.
extern const PaddedMat4A g_identityMatrix4;

// Sixteen zero bytes (math_helpers.cpp defines it): the fallback GetAimYawCurve and GetAimPitchCurve
// copy when the object has no aim attachment, and the pull StepExplosiveHat steers with when idle.
extern Quad16 g_zeroQuad;

#endif
