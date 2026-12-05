// SPDX-License-Identifier: CC0-1.0
// The GS's drawing registers as a GIF packet writes them, from the public GS documentation: the
// register numbers of an A+D write (AddGifRegisterWrite), a GIF tag's register list and PRIM value
// (BeginGifTag), and macros that pack the values of the registers the game sets up. Each macro is
// a constant expression, so the code is the constant written out.
#ifndef GS_REGISTERS_H
#define GS_REGISTERS_H

#include "common.h"

// The register numbers of an A+D write.
enum GsRegister {
    GS_SCISSOR_1 = 0x40,    // the drawing rectangle, in pixels
    GS_ALPHA_1 = 0x42,      // the blend equation
    GS_TEST_1 = 0x47,       // the alpha, destination alpha and depth tests
};

// A GIF tag's register descriptors: what each word of a packed element writes.
enum GifRegister {
    GIF_REG_RGBAQ = 0x1,    // the vertex colour
    GIF_REG_XYZF2 = 0x4,    // a vertex position (that kicks a primitive)
    GIF_REG_AD = 0xE,       // an A+D write: any register, by number
};

// A GIF tag's register list, the first descriptor in the lowest four bits.
#define GIF_REGS2(r0, r1) ((u64)(r0) | (u64)(r1) << 4)
#define GIF_REGS3(r0, r1, r2) (GIF_REGS2(r0, r1) | (u64)(r2) << 8)
#define GIF_REGS4(r0, r1, r2, r3) (GIF_REGS3(r0, r1, r2) | (u64)(r3) << 12)
#define GIF_REGS5(r0, r1, r2, r3, r4) (GIF_REGS4(r0, r1, r2, r3) | (u64)(r4) << 16)
#define GIF_REGS6(r0, r1, r2, r3, r4, r5) (GIF_REGS5(r0, r1, r2, r3, r4) | (u64)(r5) << 20)

// PRIM: the primitive type, ORed with its flags.
enum GsPrimType {
    GS_PRIM_LINE = 1,
    GS_PRIM_TRIANGLE = 3,
    GS_PRIM_TRIANGLE_STRIP = 4,
    GS_PRIM_TRIANGLE_FAN = 5,
    GS_PRIM_SPRITE = 6,
};
enum GsPrimFlag {
    GS_PRIM_GOURAUD = 0x08,     // colours interpolated across the primitive
    GS_PRIM_BLEND = 0x40,       // blended by ALPHA_1
    GS_PRIM_ANTIALIAS = 0x80,   // edges antialiased
};

// SCISSOR_1: the pixels drawn, x0 to x1 and y0 to y1 inclusive.
#define GS_SCISSOR(x0, x1, y0, y1) ((u64)(x0) | (u64)(x1) << 16 | (u64)(y0) << 32 | (u64)(y1) << 48)

// ALPHA_1: colour = (A - B) * C + D, each picked from the source, the destination or zero (C
// from the source's or the destination's alpha).
enum GsBlendInput { GS_BLEND_SOURCE = 0, GS_BLEND_DEST = 1, GS_BLEND_ZERO = 2 };
#define GS_ALPHA(a, b, c, d) ((a) | (b) << 2 | (c) << 4 | (d) << 6)
// The usual blend: the source over the destination by the source's alpha.
#define GS_ALPHA_NORMAL GS_ALPHA(GS_BLEND_SOURCE, GS_BLEND_DEST, GS_BLEND_SOURCE, GS_BLEND_DEST)

// TEST_1: an alpha test (on, method, reference, what a failing pixel still writes), a destination
// alpha test (on, the alpha bit a pixel must have) and a depth test (on, method).
enum GsAlphaTestMethod { GS_ATEST_NEVER = 0 };
enum GsAlphaFail { GS_AFAIL_FRAME_ONLY = 1, GS_AFAIL_RGB_ONLY = 3 };
enum GsDepthTestMethod { GS_ZTEST_ALWAYS = 1, GS_ZTEST_GREATER = 3 };
#define GS_TEST(ate, atst, aref, afail, date, datm, zte, ztst) \
    ((ate) | (atst) << 1 | (aref) << 4 | (afail) << 12 | (date) << 14 | (datm) << 15 | (zte) << 16 | (ztst) << 17)

#endif
