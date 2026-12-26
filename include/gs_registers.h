// SPDX-License-Identifier: CC0-1.0
// The GS's registers, from the public GS documentation: the numbers of the drawing registers, a GIF
// tag's fields, macros that pack the values of the registers the game sets up, and the privileged
// registers.
#ifndef GS_REGISTERS_H
#define GS_REGISTERS_H

#include "common.h"

// The register numbers of an A+D write.
enum GsRegister {
    GS_PRIM = 0x00,         // the primitive type and its flags
    GS_RGBAQ = 0x01,        // the vertex color and q
    GS_XYZ2 = 0x05,         // a vertex position without fog (that kicks a primitive)
    GS_TEX0_1 = 0x06,       // the texture: its buffer, size and format
    GS_TEX0_2 = 0x07,       // each _2 register: the _1 one's for drawing context 2 (a GS_PRIM_CONTEXT2 primitive)
    GS_CLAMP_1 = 0x08,      // how texture coordinates wrap
    GS_CLAMP_2 = 0x09,
    GS_TEX1_1 = 0x14,       // the texture's filtering
    GS_TEX1_2 = 0x15,
    GS_XYOFFSET_1 = 0x18,   // the offset from primitive coordinates to the frame (drawing environment)
    GS_XYOFFSET_2 = 0x19,
    GS_PRMODECONT = 0x1A,   // whether PRIM or PRMODE gives the primitive's attributes
    GS_FOGCOL = 0x3D,       // the color fogged primitives fade to
    GS_TEXFLUSH = 0x3F,     // any write waits for texture uploads to finish
    GS_SCISSOR_1 = 0x40,    // the drawing rectangle, in pixels
    GS_SCISSOR_2 = 0x41,
    GS_ALPHA_1 = 0x42,      // the blend equation
    GS_ALPHA_2 = 0x43,
    GS_DTHE = 0x45,         // dithering on or off
    GS_COLCLAMP = 0x46,     // colors clamp (else wrap) to 0..255
    GS_TEST_1 = 0x47,       // the alpha, destination alpha and depth tests
    GS_TEST_2 = 0x48,
    GS_FRAME_1 = 0x4C,      // the frame buffer: base page, width (in 64 pixels), format
    GS_FRAME_2 = 0x4D,
    GS_ZBUF_1 = 0x4E,       // the z buffer: base page, format, write mask
    GS_ZBUF_2 = 0x4F,
    GS_BITBLTBUF = 0x50,    // an image transfer's source and destination buffers
    GS_TRXPOS = 0x51,       // an image transfer's source and destination corners
    GS_TRXREG = 0x52,       // an image transfer's width and height, in pixels
    GS_TRXDIR = 0x53,       // an image transfer's direction; a write starts it
    GS_FINISH = 0x61,       // a write raises FINISH once everything before it is drawn
};

// A GIF tag's register descriptors: what each word of a packed element writes.
enum GifRegister {
    GIF_REG_RGBAQ = 0x1,    // the vertex color
    GIF_REG_ST = 0x2,       // a vertex's texture coordinates s, t and q
    GIF_REG_UV = 0x3,       // a vertex's texel coordinates
    GIF_REG_XYZF2 = 0x4,    // a vertex position (that kicks a primitive)
    GIF_REG_XYZ2 = 0x5,     // a vertex position without fog (that kicks a primitive)
    GIF_REG_AD = 0xE,       // an A+D write: any register, by number
    GIF_REG_NOP = 0xF,      // a word that writes nothing
};

// A GIF tag's first doubleword: the loop count (NLOOP) in the low 15 bits, then these fields.
#define GIF_TAG_EOP 0x8000          // the last tag of the packet
#define GIF_TAG_PRE_SHIFT 46        // bit 46: the PRIM field below is written to PRIM
#define GIF_TAG_PRIM_SHIFT 47       // bits 47..57: the PRIM register's value
#define GIF_TAG_FLG_SHIFT 58        // bits 58..59: the data format (GifTagFormat)
#define GIF_TAG_NREG_SHIFT 60       // bits 60..63: the number of register descriptors
enum GifTagFormat {
    GIF_FLG_PACKED = 0,     // a quadword per register
    GIF_FLG_REGLIST = 1,    // a doubleword per register
    GIF_FLG_IMAGE = 2,      // raw quadwords for an image transfer
};

// A GIF tag's register list, the first descriptor in the lowest four bits.
#define GIF_REGS2(r0, r1) ((u64)(r0) | (u64)(r1) << 4)
#define GIF_REGS3(r0, r1, r2) (GIF_REGS2(r0, r1) | (u64)(r2) << 8)
#define GIF_REGS4(r0, r1, r2, r3) (GIF_REGS3(r0, r1, r2) | (u64)(r3) << 12)
#define GIF_REGS5(r0, r1, r2, r3, r4) (GIF_REGS4(r0, r1, r2, r3) | (u64)(r4) << 16)
#define GIF_REGS6(r0, r1, r2, r3, r4, r5) (GIF_REGS5(r0, r1, r2, r3, r4) | (u64)(r5) << 20)
#define GIF_REGS7(r0, r1, r2, r3, r4, r5, r6) (GIF_REGS6(r0, r1, r2, r3, r4, r5) | (u64)(r6) << 24)
#define GIF_REGS8(r0, r1, r2, r3, r4, r5, r6, r7) (GIF_REGS7(r0, r1, r2, r3, r4, r5, r6) | (u64)(r7) << 28)
#define GIF_REGS9(r0, r1, r2, r3, r4, r5, r6, r7, r8) (GIF_REGS8(r0, r1, r2, r3, r4, r5, r6, r7) | (u64)(r8) << 32)
#define GIF_REGS10(r0, r1, r2, r3, r4, r5, r6, r7, r8, r9) (GIF_REGS9(r0, r1, r2, r3, r4, r5, r6, r7, r8) | (u64)(r9) << 36)

// PRIM: the primitive type, ORed with its flags.
enum GsPrimType {
    GS_PRIM_POINT = 0,
    GS_PRIM_LINE = 1,
    GS_PRIM_TRIANGLE = 3,
    GS_PRIM_TRIANGLE_STRIP = 4,
    GS_PRIM_TRIANGLE_FAN = 5,
    GS_PRIM_SPRITE = 6,
};
enum GsPrimFlag {
    GS_PRIM_GOURAUD = 0x08,     // colors interpolated across the primitive
    GS_PRIM_TEXTURED = 0x10,    // textured by TEX0_1
    GS_PRIM_FOG = 0x20,         // fogged by the vertex's F and FOGCOL
    GS_PRIM_BLEND = 0x40,       // blended by ALPHA_1
    GS_PRIM_ANTIALIAS = 0x80,   // edges antialiased
    GS_PRIM_UV = 0x100,         // texel coordinates given as UV rather than STQ
    GS_PRIM_CONTEXT2 = 0x200,   // drawn with the context 2 registers (TEX0_2, SCISSOR_2...)
};

// RGBAQ: a vertex color and the bits of q, a float. Only textured drawing uses q; the untextured packets pass 1, which is
// not 1.0, or 0.
#define GS_RGBAQ_BITS(r, g, b, a, qBits) \
    ((u64)(r) | (u64)(g) << 8 | (u64)(b) << 16 | (u64)(a) << 24 | (u64)(qBits) << 32)

// An alpha, or a fixed blend factor, of 1.0.
#define GS_ALPHA_ONE 0x80

// SCISSOR_1: the pixels drawn, x0 to x1 and y0 to y1 inclusive.
#define GS_SCISSOR(x0, x1, y0, y1) ((u64)(x0) | (u64)(x1) << 16 | (u64)(y0) << 32 | (u64)(y1) << 48)

// ALPHA_1: color = (A - B) * C + D, each picked from the source, the destination or zero (C
// from the source's or the destination's alpha).
enum GsBlendInput { GS_BLEND_SOURCE = 0, GS_BLEND_DEST = 1, GS_BLEND_ZERO = 2, GS_BLEND_FIX = 2 /* C only: FIX */ };
#define GS_ALPHA(a, b, c, d) ((a) | (b) << 2 | (c) << 4 | (d) << 6)
// The same with the fixed alpha C = GS_BLEND_FIX picks (0x80 is 1.0).
#define GS_ALPHA_FIX(a, b, c, d, fix) ((u64)GS_ALPHA(a, b, c, d) | (u64)(fix) << 32)
// The usual blend: the source over the destination by the source's alpha.
#define GS_ALPHA_NORMAL GS_ALPHA(GS_BLEND_SOURCE, GS_BLEND_DEST, GS_BLEND_SOURCE, GS_BLEND_DEST)

// TEST_1: an alpha test (on, method, reference, what a failing pixel still writes), a destination
// alpha test (on, the alpha bit a pixel must have) and a depth test (on, method).
enum GsAlphaTestMethod { GS_ATEST_NEVER = 0, GS_ATEST_ALWAYS = 1, GS_ATEST_GEQUAL = 5 };
enum GsAlphaFail { GS_AFAIL_KEEP = 0, GS_AFAIL_FRAME_ONLY = 1, GS_AFAIL_DEPTH_ONLY = 2, GS_AFAIL_RGB_ONLY = 3 };
enum GsDepthTestMethod { GS_ZTEST_ALWAYS = 1, GS_ZTEST_GEQUAL = 2, GS_ZTEST_GREATER = 3 };
#define GS_TEST(ate, atst, aref, afail, date, datm, zte, ztst) \
    ((ate) | (atst) << 1 | (aref) << 4 | (afail) << 12 | (date) << 14 | (datm) << 15 | (zte) << 16 | (ztst) << 17)
// Tests the depth alone, by a GsDepthTestMethod.
#define GS_TEST_DEPTH(method) GS_TEST(0, GS_ATEST_NEVER, 0, GS_AFAIL_KEEP, 0, 0, 1, (u64)(method))
// Draws every pixel, whatever the depth.
#define GS_TEST_DRAW_ALL GS_TEST(0, GS_ATEST_NEVER, 0, GS_AFAIL_KEEP, 0, 0, 1, GS_ZTEST_ALWAYS)
// The same but for the depth, which is not written: no pixel passes the alpha test, and one that fails still writes
// its color.
#define GS_TEST_COLOR_ONLY GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)

// CLAMP_1: each texture axis repeats or clamps at the texture's edge (s, then t).
enum GsWrapMode { GS_WRAP_REPEAT = 0, GS_WRAP_CLAMP = 1 };
#define GS_CLAMP(wms, wmt) ((wms) | (wmt) << 2)

// TEX1_1: the filters for a magnified and a minified texture.
enum GsTextureFilter { GS_FILTER_NEAREST = 0, GS_FILTER_LINEAR = 1 };
#define GS_TEX1_FILTER(mmag, mmin) ((mmag) << 5 | (mmin) << 6)
#define GS_TEX1_LCM_FIXED 0x1      // the level of detail from K alone

// TEX0_1: the texture's base block, width (in 64 pixels), pixel format, log2 size, whether its
// alpha is used and how it combines with the vertex color.
// (GS_PSMT8 and GS_PSMT4 index a palette; GS_PSMZ32 is a z buffer's.)
enum GsPixelFormat { GS_PSMCT32 = 0, GS_PSMT8 = 0x13, GS_PSMT4 = 0x14, GS_PSMZ32 = 0x30 };
// FRAME_n: the frame buffer's base page (2048 words) and width in 64 pixels.
#define GS_FRAME(fbp, fbw) ((u64)(fbp) | (u64)(fbw) << 16)
#define GS_FRAME_FBP(frame) ((frame) & 0x1FF)
#define GS_FRAME_FBW(frame) ((frame) >> 16 & 0x3F)
#define GS_FRAME_PSM(frame) ((frame) >> 24 & 0x3F)
// ZBUF_n: the z buffer's base page, format and whether z writes are masked off.
#define GS_ZBUF(zbp, psm, zmsk) ((u64)(zbp) | (u64)(psm) << 24 | (u64)(zmsk) << 32)
#define GS_ZBUF_ZBP(zbuf) ((zbuf) & 0x1FF)
#define GS_ZBUF_PSM(zbuf) ((zbuf) >> 24 & 0xF)
#define GS_BLOCKS_PER_PAGE 32   // TEX0's base counts blocks, FRAME's and ZBUF's pages
enum GsTextureFunction { GS_TFX_MODULATE = 0, GS_TFX_DECAL = 1 };
#define GS_TFX_FIELD_MASK 3     // TEX0's TFX field, all bits (as GS_TEX0's tfx)
#define GS_TEX0(tbp, tbw, psm, tw, th, tcc, tfx) \
    ((u64)(tbp) | (u64)(tbw) << 14 | (u64)(psm) << 20 | (u64)(tw) << 26 | (u64)(th) << 30 | (u64)(tcc) << 34 | (u64)(tfx) << 35)

// An image transfer: BITBLTBUF's destination buffer (base block, width in 64 pixels, format),
// TRXPOS's destination corner, TRXREG's size and TRXDIR's direction.
#define GS_BITBLTBUF_DEST(dbp, dbw, dpsm) ((u64)(dbp) << 32 | (u64)(dbw) << 48 | (u64)(dpsm) << 56)
#define GS_TRXPOS_DEST(dsax, dsay) ((u64)(dsax) << 32 | (u64)(dsay) << 48)
#define GS_TRXREG(rrw, rrh) ((u64)(rrw) | (u64)(rrh) << 32)
enum GsTransferDirection { GS_TRXDIR_HOST_TO_LOCAL = 0 };

// The GS's privileged registers, written by the EE directly (the display, not drawing).
#define GS_DRAW_CENTER 0x800        // primitive coordinates 2048, 2048 are the drawing area's center
// The primitive coordinate (12.4 fixed point) of a pixel counted from the drawing area's center.
#define GS_DRAW_COORD(pixel) ((GS_DRAW_CENTER + (pixel)) << 4)
#define GS_VIDEO_MODE_NTSC 2        // ResetGs's video modes
#define GS_VIDEO_MODE_PAL 3
#define GS_RESET_FULL 0             // ResetGs's mode that resets the GS
#define GS_PMODE_EN1 0x1            // PMODE: read circuit 1 shown
#define GS_PMODE_MMOD 0x20          // PMODE: the circuits blend by ALP rather than by pixel alpha
// A privileged register's contents at an address.
#define GS_PRIV_REGISTER(address) (*(volatile u64*)(address))
#define GS_REG_PMODE 0x12000000     // which read circuits show, and how they blend
#define GS_REG_SMODE2 0x12000020    // interlacing, field or frame mode
#define GS_REG_DISPFB1 0x12000070   // read circuit 1's frame buffer
#define GS_REG_DISPLAY1 0x12000080  // read circuit 1's position and size on the screen
#define GS_REG_DISPFB2 0x12000090   // read circuit 2's frame buffer
#define GS_REG_DISPLAY2 0x120000A0  // read circuit 2's position and size on the screen
#define GS_REG_EXTDATA 0x120000C0   // the feedback write's source area
#define GS_REG_BGCOLOR 0x120000E0   // the background color behind both circuits
#define GS_REG_CSR 0x12001000       // the GS's control and status register
#define GS_CSR_FINISH 0x2           // FINISH: set once a FINISH write's drawing is done; a write clears it
#define GS_CSR_FIELD_SHIFT 13       // bit 13: the field being shown (1 odd)
#define GS_IMR_FINISH_MASK 0x200    // IMR bit 9: masks the FINISH interrupt
#define GS_CSR_FLUSH 0x100          // a write flushes the GS's FIFO
#define GS_CSR_RESET 0x200          // a write resets the GS
#define GS_CSR_REVISION_SHIFT 16    // bits 16-23: the GS's revision

// A texel, and half of one (a texel's center), in the GS's texture coordinates (12.4 fixed point).
#define TEXEL_GS_UNITS 0x10
#define HALF_TEXEL_GS_UNITS 8

#endif
